# BTC Plugins

This repository is the website https://abmreal1.github.io/btc-plugins/ and the source of BTC Connect, the Mac and Windows app that installs everything on it.

## The owner's standing request

Whenever you finish a plugin or an app for the owner, or an update to one, publish it here so that it reaches the website and BTC Connect. Publishing makes it public, so do it only for finished work the owner made, and tell them it is out. If they said to keep something private, or it isn't finished or tested, leave it out and say so.

## How to publish

1. Make a branch named `inbox/<plugin-name>` from `main`.
2. Add `inbox/release.json`: `{"name": "Plugin Name", "about": "One sentence on what it does."}`
3. Add to `inbox/files/`:
   - `<Name>-Mac.pkg` (VST3 and AU, or an app)
   - `<Name>-Windows.zip` with a `VST3` folder inside. For a Windows app, add its `<Name>-Windows-Setup.exe` instead.
   - `<Name>.jpg` or `.png`, a screenshot of its window
4. Split any file over 90 MB: `split -b 90m -d -a 2 File.pkg File.pkg.part`
5. Push the branch. The "Publish from inbox" workflow makes the release, deletes the branch, builds the Windows Setup.exe and updates `catalog.json`.
6. Check that "Update the plugin list" passed and that the name is in `catalog.json` on `main`.

Use the same name again to ship an update. The owner can also publish by hand on the site's Upload page; both ways end in the same place.

## How it fits together

- `tools/build_catalog.py` opens every published release and writes `catalog.json`. Never edit `catalog.json` by hand.
- `descriptions.json` holds descriptions for plugins that came in a pack. In a new pack, put `Name: description` lines in the release text.
- `connect/` is the app (Tauri). `connect-app.yml` builds it, tests it with the real plugins, and publishes it from `main`. Raise the version in both `connect/src-tauri/tauri.conf.json` and `Cargo.toml` to announce an update.
- `singles.yml` runs after the list changes. It turns every plugin in `catalog.json` that has no release of its own into `<Name>-Mac.pkg` and `<Name>-Windows-Setup.exe` in the `btc-connect-installers` release. The Download buttons on the site's plugin cards use them.
- `vyno-everything` is the big installer at the top of the page. The page takes the newest files from that release.
- The releases `btc-connect`, `btc-connect-files` and `btc-connect-installers` are made for the app and the site. Don't delete them.
