#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]
mod core;
use crate::core::{Catalog, Item};
use serde_json::{json, Value};
use std::{collections::BTreeMap, path::Path, sync::Mutex};
use tauri::{AppHandle, Emitter, Manager, State};

#[derive(Default)]
struct Store { list: Mutex<Catalog>, busy: Mutex<()> }

async fn work<T: Send + 'static>(f: impl FnOnce() -> Result<T, String> + Send + 'static) -> Result<T, String> {
    tauri::async_runtime::spawn_blocking(f).await.map_err(|e| e.to_string())?
}
fn find(app: &AppHandle, ids: &[String]) -> Vec<Item> {
    let s: State<Store> = app.state();
    let l = s.list.lock().unwrap();
    l.items.iter().filter(|i| ids.contains(&i.id)).cloned().collect()
}

#[tauri::command]
async fn load(app: AppHandle) -> Result<Value, String> {
    work(move || {
        let (c, online) = core::catalog()?;
        let status: BTreeMap<_, _> = c.items.iter().map(|i| (i.id.clone(), core::status(i))).collect();
        let v = json!({ "list": c, "status": status, "online": online, "system": if cfg!(windows) { "win" } else { "mac" }, "version": env!("CARGO_PKG_VERSION") });
        *app.state::<Store>().list.lock().unwrap() = c;
        Ok(v)
    }).await
}
#[tauri::command]
async fn install(app: AppHandle, ids: Vec<String>) -> Result<Value, String> {
    work(move || {
        let store: State<Store> = app.state();
        let _one = store.busy.lock().unwrap();
        let items = find(&app, &ids);
        let mut last = (String::new(), 0u64);
        let bad = core::install(&items, &mut |id, step, got, all| {
            // At most one message per percent.
            let pc = if all > 0 { (got * 100 / all).min(100) } else { 100 };
            if step != "download" || last != (id.to_string(), pc) { last = (id.to_string(), pc); let _ = app.emit("progress", json!({ "id": id, "step": step, "percent": pc })); }
        });
        let status: BTreeMap<_, _> = items.iter().map(|i| (i.id.clone(), core::status(i))).collect();
        Ok(json!({ "failed": bad, "status": status }))
    }).await
}
#[tauri::command]
async fn uninstall(app: AppHandle, id: String) -> Result<&'static str, String> {
    work(move || {
        let store: State<Store> = app.state();
        let _one = store.busy.lock().unwrap();
        let it = find(&app, &[id]).pop().ok_or("That plugin isn't in the list any more.")?;
        core::uninstall(&it)?;
        Ok(core::status(&it))
    }).await
}
#[tauri::command]
fn open_site(part: String) -> Result<(), String> { core::open(&format!("{}{part}", core::SITE)) }

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() == 3 && args[1] == "--apply" {
        let file = Path::new(&args[2]);
        let r = std::fs::read_to_string(file).map_err(|e| e.to_string()).and_then(|t| serde_json::from_str(&t).map_err(|e| e.to_string())).and_then(|j| core::apply(&j));
        if let Err(e) = r { let _ = std::fs::write(file.with_extension("log"), e); std::process::exit(1); }
        return;
    }
    if args.len() == 3 && args[1] == "--self-test" {
        let mut out = String::new();
        let r = core::self_test(&mut |l| { out += &l; out += "\n"; });
        if let Err(e) = &r { out += &format!("FAILED: {e}\n"); }
        let _ = std::fs::write(&args[2], out);
        std::process::exit(r.is_err() as i32);
    }
    tauri::Builder::default().manage(Store::default())
        .invoke_handler(tauri::generate_handler![load, install, uninstall, open_site])
        .run(tauri::generate_context!()).expect("BTC Connect could not start");
}
