//! Finds, downloads, installs and removes plugins. Knows nothing about the window.
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use std::{collections::BTreeMap, env, fs, io::{self, Read, Write}, path::{Path, PathBuf}, process::Command};

const CATALOG: &str = "https://raw.githubusercontent.com/abmreal1/btc-plugins/main/catalog.json";
const DOWNLOADS: &str = "https://github.com/abmreal1/btc-plugins/releases/download/";
pub const SITE: &str = "https://abmreal1.github.io/btc-plugins/";
pub type Res<T> = Result<T, String>;

#[derive(Clone, Serialize, Deserialize)]
pub struct Bundle { pub folder: String, pub name: String, pub tree: String }
#[derive(Clone, Serialize, Deserialize)]
pub struct Part {
    pub url: String, pub size: u64, pub sha256: String, pub files: Vec<Bundle>,
    #[serde(default, skip_serializing_if = "Option::is_none")] pub arch: Option<Vec<String>>,
    #[serde(default, skip_serializing_if = "Option::is_none")] pub installer: Option<String>,
}
#[derive(Clone, Serialize, Deserialize)]
pub struct Item {
    pub id: String, pub name: String, pub kind: String, #[serde(default)] pub about: String,
    #[serde(default)] pub version: String, #[serde(default)] pub added: String, #[serde(default)] pub picture: Option<String>,
    pub mac: Option<Part>, pub win: Option<Part>,
}
impl Item {
    pub fn part(&self) -> Option<&Part> { if cfg!(windows) { self.win.as_ref() } else { self.mac.as_ref() } }
}
#[derive(Clone, Default, Serialize, Deserialize)]
pub struct AppInfo { #[serde(default)] pub version: String }
#[derive(Clone, Default, Serialize, Deserialize)]
pub struct Catalog { pub items: Vec<Item>, #[serde(default)] pub app: AppInfo }

fn say<E: std::fmt::Display>(what: &str) -> impl Fn(E) -> String + '_ { move |e| format!("{what} ({e})") }

/// Our own folder, for the saved list and the record of apps that came as installers.
fn data_dir() -> Res<PathBuf> {
    let d = if cfg!(windows) { PathBuf::from(env::var("LOCALAPPDATA").map_err(|e| e.to_string())?).join("BTC Connect Data") }
        else { home()?.join("Library/Application Support/BTC Connect") };
    fs::create_dir_all(&d).map_err(say("Could not make the data folder"))?;
    Ok(d)
}
fn home() -> Res<PathBuf> { env::var(if cfg!(windows) { "USERPROFILE" } else { "HOME" }).map(PathBuf::from).map_err(|e| e.to_string()) }

/// Where a kind of bundle goes. The first folder is where we install; the others are only checked.
fn folders(kind: &str) -> Res<Vec<PathBuf>> {
    if cfg!(windows) {
        if kind != "VST3" { return Err(format!("{kind} can't be installed on Windows")); }
        let common = env::var("CommonProgramW6432").or_else(|_| env::var("CommonProgramFiles")).map_err(|e| e.to_string())?;
        return Ok(vec![PathBuf::from(common).join("VST3")]);
    }
    let h = home()?;
    Ok(match kind {
        "VST3" | "Components" => vec![h.join("Library/Audio/Plug-Ins").join(kind), Path::new("/Library/Audio/Plug-Ins").join(kind)],
        "Applications" => vec![h.join("Applications"), PathBuf::from("/Applications")],
        _ => return Err(format!("Unknown folder {kind}")),
    })
}
/// The list comes from the internet, so a name must be one plain bundle name and never a path.
fn check_name(b: &Bundle) -> Res<()> {
    let ext = match b.folder.as_str() { "VST3" => ".vst3", "Components" => ".component", "Applications" => ".app", _ => return Err("Unknown folder".into()) };
    if b.name.len() <= ext.len() || !b.name.ends_with(ext) || b.name.starts_with('.') || b.name.contains(['/', '\\', ':', '\0']) { return Err(format!("Bad name: {}", b.name)); }
    Ok(())
}

pub fn catalog() -> Res<(Catalog, bool)> {
    let saved = data_dir()?.join("catalog.json");
    let fresh = ureq::get(CATALOG).set("Cache-Control", "no-cache").timeout(std::time::Duration::from_secs(20)).call()
        .map_err(|e| e.to_string()).and_then(|r| r.into_string().map_err(|e| e.to_string()))
        .and_then(|t| serde_json::from_str::<Catalog>(&t).map(|c| (t, c)).map_err(|e| e.to_string()));
    match fresh {
        Ok((text, c)) => { let _ = fs::write(&saved, text); Ok((c, true)) }
        Err(e) => fs::read_to_string(&saved).ok().and_then(|t| serde_json::from_str(&t).ok()).map(|c| (c, false))
            .ok_or(format!("The plugin list didn't load. Check your internet connection. ({e})")),
    }
}

fn hex(h: Sha256) -> String { h.finalize().iter().map(|b| format!("{b:02x}")).collect() }
fn file_sha(p: &Path) -> io::Result<String> {
    let (mut f, mut h, mut buf) = (fs::File::open(p)?, Sha256::new(), vec![0u8; 1 << 20]);
    loop { let n = f.read(&mut buf)?; if n == 0 { return Ok(hex(h)); } h.update(&buf[..n]); }
}
/// Same fingerprint as tree_sha in tools/build_catalog.py.
pub fn tree_sha(root: &Path) -> io::Result<String> {
    fn walk(d: &Path, rel: &str, out: &mut BTreeMap<Vec<u8>, String>) -> io::Result<()> {
        for e in fs::read_dir(d)? {
            let e = e?; let (t, n) = (e.file_type()?, e.file_name().to_string_lossy().into_owned());
            if t.is_symlink() || n == ".DS_Store" { continue; }
            let r = if rel.is_empty() { n } else { format!("{rel}/{n}") };
            if t.is_dir() { walk(&e.path(), &r, out)? } else { out.insert(r.into_bytes(), file_sha(&e.path())?); }
        }
        Ok(())
    }
    let mut rows = BTreeMap::new(); walk(root, "", &mut rows)?;
    let mut h = Sha256::new();
    for (r, s) in rows { h.update(&r); h.update(b"\0"); h.update(s.as_bytes()); h.update(b"\n"); }
    Ok(hex(h))
}

fn record() -> BTreeMap<String, String> {
    data_dir().ok().and_then(|d| fs::read_to_string(d.join("installers.json")).ok()).and_then(|t| serde_json::from_str(&t).ok()).unwrap_or_default()
}
/// "none", "installed", "update", "missing" (not made for this system) or "chip" (needs Apple Silicon).
pub fn status(it: &Item) -> &'static str {
    let Some(p) = it.part() else { return "missing" };
    if let Some(a) = &p.arch {
        let me = if env::consts::ARCH == "aarch64" { "arm64" } else { env::consts::ARCH };
        if !a.iter().any(|x| x == me) { return "chip"; }
    }
    if p.installer.is_some() { return match record().get(&it.id) { None => "none", Some(s) if *s == p.sha256 => "installed", _ => "update" }; }
    let (mut there, mut same) = (0, 0);
    for b in &p.files {
        if check_name(b).is_err() { return "missing"; }
        let copies: Vec<_> = folders(&b.folder).unwrap_or_default().into_iter().map(|d| d.join(&b.name)).filter(|x| x.exists()).collect();
        if copies.is_empty() { continue; }
        there += 1;
        if copies.iter().all(|c| tree_sha(c).map(|t| t == b.tree).unwrap_or(false)) { same += 1; }
    }
    if there == 0 { "none" } else if same == p.files.len() { "installed" } else { "update" }
}

pub fn download(p: &Part, to: &Path, tick: &mut dyn FnMut(u64)) -> Res<()> {
    if !p.url.starts_with(DOWNLOADS) || p.url.contains("..") { return Err("That download isn't from BTC Plugins.".into()); }
    let r = ureq::get(&p.url).call().map_err(say("The download didn't start"))?;
    let (mut r, mut f) = (r.into_reader(), fs::File::create(to).map_err(say("Could not save the download"))?);
    let (mut h, mut buf, mut got) = (Sha256::new(), vec![0u8; 1 << 16], 0u64);
    loop {
        let n = r.read(&mut buf).map_err(say("The download stopped"))?;
        if n == 0 { break; }
        f.write_all(&buf[..n]).map_err(say("Could not save the download"))?;
        h.update(&buf[..n]); got += n as u64; tick(got);
    }
    if hex(h) != p.sha256 { return Err("The download was damaged. Try again.".into()); }
    Ok(())
}

fn unzip(zip: &Path, to: &Path) -> Res<()> {
    #[cfg(windows)] {
        let f = fs::File::open(zip).map_err(|e| e.to_string())?;
        zip::ZipArchive::new(f).and_then(|mut z| z.extract(to)).map_err(say("Could not unpack the download"))
    }
    #[cfg(not(windows))] { run(Command::new("/usr/bin/ditto").args(["-x", "-k"]).arg(zip).arg(to), "Could not unpack the download") }
}
#[cfg(not(windows))]
fn run(c: &mut Command, what: &str) -> Res<()> {
    let o = c.output().map_err(say(what))?;
    if o.status.success() { Ok(()) } else { Err(format!("{what} ({})", String::from_utf8_lossy(&o.stderr).trim())) }
}
fn copy_tree(from: &Path, to: &Path) -> Res<()> {
    #[cfg(not(windows))] { run(Command::new("/usr/bin/ditto").arg(from).arg(to), "Could not copy the plugin") }
    #[cfg(windows)] {
        fn go(a: &Path, b: &Path) -> io::Result<()> {
            fs::create_dir_all(b)?;
            for e in fs::read_dir(a)? { let e = e?; let t = b.join(e.file_name()); if e.file_type()?.is_dir() { go(&e.path(), &t)? } else { fs::copy(e.path(), t)?; } }
            Ok(())
        }
        go(from, to).map_err(say("Could not copy the plugin"))
    }
}

/// Unpacked files to put in place, and bundles to take away. On Windows this is handed to an admin copy of the app.
#[derive(Default, Serialize, Deserialize)]
pub struct Job { pub add: Vec<(PathBuf, Bundle)>, pub remove: Vec<Bundle> }

pub fn apply(job: &Job) -> Res<()> {
    let mut bad = vec![];
    for (from, b) in &job.add { if let Err(e) = put(from, b) { bad.push(format!("{}: {e}", b.name)); } }
    for b in &job.remove { if let Err(e) = take(b) { bad.push(format!("{}: {e}", b.name)); } }
    if bad.is_empty() { Ok(()) } else { Err(bad.join("\n")) }
}
const BUSY: &str = "It may be in use. Close your DAW and try again";
fn put(from: &Path, b: &Bundle) -> Res<()> {
    check_name(b)?;
    if tree_sha(from).map_err(|e| e.to_string())? != b.tree { return Err("The files don't match the list. Try again.".into()); }
    let dir = folders(&b.folder)?.remove(0);
    fs::create_dir_all(&dir).map_err(say("Could not open the plugin folder"))?;
    let (dest, new, old) = (dir.join(&b.name), dir.join(format!(".btc-new-{}", b.name)), dir.join(format!(".btc-old-{}", b.name)));
    let _ = fs::remove_dir_all(&new); let _ = fs::remove_dir_all(&old);
    if let Err(e) = copy_tree(from, &new) { let _ = fs::remove_dir_all(&new); return Err(e); }
    let had = dest.exists();
    if had { if let Err(e) = fs::rename(&dest, &old) { let _ = fs::remove_dir_all(&new); return Err(say(BUSY)(e)); } }
    if let Err(e) = fs::rename(&new, &dest) {
        if had { let _ = fs::rename(&old, &dest); }
        let _ = fs::remove_dir_all(&new);
        return Err(say(BUSY)(e));
    }
    let _ = fs::remove_dir_all(&old);
    Ok(())
}
fn take(b: &Bundle) -> Res<()> {
    check_name(b)?;
    let p = folders(&b.folder)?.remove(0).join(&b.name);
    if !p.exists() { return Ok(()); }
    // Move it aside first, so a plugin that is in use is left whole.
    let old = p.with_file_name(format!(".btc-old-{}", b.name));
    let _ = fs::remove_dir_all(&old);
    fs::rename(&p, &old).map_err(say(BUSY))?;
    if let Err(e) = fs::remove_dir_all(&old) { let _ = fs::rename(&old, &p); return Err(say(BUSY)(e)); }
    Ok(())
}

/// Runs a job, asking for permission only where the system needs it.
pub fn perform(job: &Job, work: &Path) -> Res<()> {
    #[cfg(not(windows))] {
        let _ = work;
        apply(job)?;
        // Older copies in the Mac's shared folders would hide the new ones from some DAWs.
        let mut extra = vec![];
        for b in job.add.iter().map(|x| &x.1).chain(&job.remove) { for d in folders(&b.folder)?.into_iter().skip(1) { let p = d.join(&b.name); if p.exists() { extra.push(p); } } }
        if extra.is_empty() { return Ok(()); }
        let script = "on run argv\nset c to \"/bin/rm -rf\"\nrepeat with p in argv\nset c to c & \" \" & quoted form of p\nend repeat\ndo shell script c with prompt \"BTC Connect wants to remove an older copy from your Mac's shared plugin folder.\" with administrator privileges\nend run";
        run(Command::new("/usr/bin/osascript").arg("-e").arg(script).args(extra), "An older copy is still in the shared plugin folder")
    }
    #[cfg(windows)] {
        use std::os::windows::process::CommandExt;
        let dir = folders("VST3")?.remove(0);
        let probe = dir.join(".btc-check");
        if fs::create_dir_all(&probe).is_ok() { let _ = fs::remove_dir(&probe); return apply(job); }
        let (file, log) = (work.join("job.json"), work.join("job.log"));
        fs::write(&file, serde_json::to_string(job).unwrap()).map_err(|e| e.to_string())?;
        let me = env::current_exe().map_err(|e| e.to_string())?;
        let ps = "$ErrorActionPreference='Stop'; $p = Start-Process -FilePath $env:BTC_EXE -ArgumentList ('--apply \"' + $env:BTC_JOB + '\"') -Verb RunAs -Wait -PassThru; exit $p.ExitCode";
        let s = Command::new("powershell.exe").args(["-NoProfile", "-NonInteractive", "-Command", ps]).env("BTC_EXE", me).env("BTC_JOB", &file).creation_flags(0x0800_0000).status().map_err(|e| e.to_string())?;
        if s.success() { Ok(()) } else { Err(fs::read_to_string(log).unwrap_or("Windows didn't give permission, so nothing changed.".into())) }
    }
}

pub fn work_dir() -> Res<PathBuf> {
    let d = env::temp_dir().join(format!("btc-connect-{}-{}", std::process::id(), std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos()));
    fs::create_dir_all(&d).map_err(say("Could not make a temporary folder"))?;
    Ok(d)
}

/// Downloads and installs. Gives back what went wrong for each item that failed.
pub fn install(items: &[Item], tick: &mut dyn FnMut(&str, &str, u64, u64)) -> BTreeMap<String, String> {
    let mut bad = BTreeMap::new();
    let work = match work_dir() { Ok(w) => w, Err(e) => return items.iter().map(|i| (i.id.clone(), e.clone())).collect() };
    let (mut job, mut ready) = (Job::default(), vec![]);
    for (n, it) in items.iter().enumerate() {
        let r = (|| -> Res<()> {
            let p = it.part().ok_or("Not made for this computer yet.")?;
            let got = work.join(match &p.installer { Some(f) if f.to_lowercase().ends_with(".msi") => format!("{n}.msi"), Some(_) => format!("{n}.exe"), None => format!("{n}.zip") });
            download(p, &got, &mut |b| tick(&it.id, "download", b, p.size))?;
            if p.installer.is_some() {
                tick(&it.id, "install", 0, 0);
                let s = if got.extension().is_some_and(|e| e == "msi") { Command::new("msiexec").arg("/i").arg(&got).status() } else { Command::new("cmd").args(["/C", "start", "", "/WAIT"]).arg(&got).status() };
                if !s.map_err(say("The installer didn't open"))?.success() { return Err("The installer was closed before it finished.".into()); }
                let mut r = record(); r.insert(it.id.clone(), p.sha256.clone());
                return fs::write(data_dir()?.join("installers.json"), serde_json::to_string(&r).unwrap()).map_err(|e| e.to_string());
            }
            let open = work.join(n.to_string());
            unzip(&got, &open)?; let _ = fs::remove_file(&got);
            for b in &p.files { check_name(b)?; job.add.push((open.join(&b.folder).join(&b.name), b.clone())); }
            ready.push(it);
            Ok(())
        })();
        if let Err(e) = r { bad.insert(it.id.clone(), e); }
    }
    if !ready.is_empty() {
        for it in &ready { tick(&it.id, "install", 0, 0); }
        if let Err(e) = perform(&job, &work) { for it in ready { if status(it) != "installed" { bad.insert(it.id.clone(), e.clone()); } } }
    }
    let _ = fs::remove_dir_all(&work);
    bad
}
pub fn uninstall(it: &Item) -> Res<()> {
    let p = it.part().ok_or("Not made for this computer.")?;
    if p.installer.is_some() { return Err("Remove this one from Windows Settings > Apps.".into()); }
    let work = work_dir()?;
    let r = perform(&Job { add: vec![], remove: p.files.clone() }, &work);
    let _ = fs::remove_dir_all(&work);
    r
}
pub fn open(url: &str) -> Res<()> {
    if !url.starts_with(SITE) { return Err("Not a BTC Plugins page.".into()); }
    let r = if cfg!(windows) { Command::new("explorer.exe").arg(url).spawn() } else { Command::new("/usr/bin/open").arg(url).spawn() };
    r.map(|_| ()).map_err(|e| e.to_string())
}

/// Installs, checks and removes real plugins on this machine. GitHub runs it on every build.
pub fn self_test(log: &mut dyn FnMut(String)) -> Res<()> {
    let text = env::var("BTC_CATALOG").ok().map(fs::read_to_string).transpose().map_err(|e| e.to_string())?;
    let c: Catalog = match text { Some(t) => serde_json::from_str(&t).map_err(|e| e.to_string())?, None => catalog()?.0 };
    let all: Vec<Item> = c.items.into_iter().filter(|i| i.part().is_some_and(|p| p.installer.is_none())).collect();
    let usable: Vec<Item> = all.into_iter().filter(|i| status(i) != "chip").collect();
    if usable.is_empty() { return Err("Nothing to test".into()); }
    let bad = install(&usable, &mut |_, _, _, _| {});
    if !bad.is_empty() { return Err(format!("{bad:?}")); }
    for i in &usable { let s = status(i); log(format!("{}: {s}", i.name)); if s != "installed" { return Err(format!("{} is {s} after installing", i.name)); } }
    // A changed file has to show up as an update, and installing again has to repair it.
    let one = &usable[0]; let b = &one.part().unwrap().files[0];
    fs::write(folders(&b.folder)?.remove(0).join(&b.name).join("Contents/changed.txt"), "x").map_err(|e| e.to_string())?;
    if status(one) != "update" { return Err("A changed plugin was not noticed".into()); }
    if !install(std::slice::from_ref(one), &mut |_, _, _, _| {}).is_empty() || status(one) != "installed" { return Err("Updating failed".into()); }
    for i in &usable { uninstall(i)?; if status(i) != "none" { return Err(format!("{} was not removed", i.name)); } }
    let evil = Bundle { folder: "VST3".into(), name: "../x.vst3".into(), tree: String::new() };
    if check_name(&evil).is_ok() { return Err("A path was accepted as a name".into()); }
    log(format!("{} installed, updated and removed", usable.len()));
    Ok(())
}
