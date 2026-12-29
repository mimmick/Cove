//! Puts the pages, pictures and lists into the apps. The pages are the TV version's own files.
//! What has to read differently on a PC is changed here, and a change that no longer fits stops the build.
use std::fmt::Write;
use std::fs;
use std::path::{Path, PathBuf};

const TV: &str = "../android-test/app/src/main";
const WEB: &str = "../android-test/web/src";

struct Pack {
    out: PathBuf,
    count: usize,
    list: String,
}
impl Pack {
    fn data(&mut self, name: &str, data: &[u8]) {
        let file = self.out.join(format!("asset{}", self.count));
        self.count += 1;
        fs::write(&file, data).unwrap();
        writeln!(self.list, "    ({name:?}, include_bytes!({:?})),", file.display().to_string()).unwrap();
    }
    fn file(&mut self, name: &str, path: &str) {
        self.data(name, &read(path));
    }
    fn text(&mut self, name: &str, path: &str, changes: &[(&str, &str)]) {
        let mut text = String::from_utf8(read(path)).unwrap().replace("\r\n", "\n");
        for (from, to) in changes {
            assert!(text.contains(from), "{path} no longer has the text {from:?}");
            text = text.replace(from, to);
        }
        self.data(name, text.as_bytes());
    }
    fn folder(&mut self, name: &str, path: &str) {
        println!("cargo:rerun-if-changed={path}");
        let mut all: Vec<_> = fs::read_dir(path).unwrap_or_else(|e| panic!("{path}: {e}")).flatten().filter(|f| f.path().is_file()).collect();
        all.sort_by_key(|f| f.file_name());
        for f in all {
            self.file(&format!("{name}/{}", f.file_name().to_string_lossy()), &f.path().display().to_string());
        }
    }
    fn begin(&mut self, name: &str) {
        writeln!(self.list, "pub static {name}: &[(&str, &[u8])] = &[").unwrap();
    }
    fn end(&mut self) {
        self.list.push_str("];\n");
    }
}
fn read(path: &str) -> Vec<u8> {
    println!("cargo:rerun-if-changed={path}");
    fs::read(path).unwrap_or_else(|e| panic!("{path}: {e}"))
}

fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    let store = std::env::var_os("CARGO_FEATURE_STORE").is_some();
    let mut p = Pack { out: std::env::var("OUT_DIR").unwrap().into(), count: 0, list: String::new() };
    let tv = |f: &str| format!("{TV}/assets/{f}");
    let font = ("Roboto,Arial,sans-serif", "\"Segoe UI\",Roboto,Arial,sans-serif");

    p.begin("HOME");
    p.file("home/cove.css", "ui/cove.css");
    p.file("home/keys.js", "ui/keys.js");
    p.file("home/keys.css", "ui/keys.css");
    p.text("home/index.html", &tv("index.html"), &[
        ("<title>Cove TV</title>", "<title>Cove</title><script src=\"bridge.js\"></script>"),
        ("<style id=\"sharedStyles\">", "<link rel=\"stylesheet\" href=\"windows.css\"><style id=\"sharedStyles\">"),
        ("\nrefresh()\n</script>", "\n</script><script src=\"keys.js\"></script><script src=\"windows.js\"></script>"),
        ("'No launchable apps found.'", "Cove.appsRevision()?'Home is empty. Open All Apps and hold OK to add an app.':'Looking for your apps…'"),
        ("if(tab===0)myList.resumeTile(items);", "items=libraryTiles.visible(items,tab);if(tab===0)myList.resumeTile(items);"),
        ("['Move on Home',()=>{tab=0;pos=order.indexOf(id);move=id;backup=order.slice()}]", "...libraryTiles.choices(a)"),
        ("order.splice(next,0,order.splice(pos,1)[0])", "libraryTiles.reorder(next)"),
        ("d.index=start+j;", "d.classList.toggle('hiddenApp',tab===2&&libraryTiles.hidden.has(item.id));d.index=start+j;"),
        ("b.game===a.game", "b.storeMedia===a.storeMedia&&b.storeGame===a.storeGame&&b.game===a.game"),
        ("if(a.game||", "if(a.storeGame)return 'Games';if(a.storeMedia)return 'Media';if(a.game||"),
        // Work tools are often called emulators too.
        ("|ppsspp|emulator|", "|ppsspp|pcsx2|rpcs3|ryujinx|cemu|xemu|bluestacks|"),
        ("OK to check Cove TV and browser updates", "OK to check for updates"),
        font,
    ]);
    p.text("home/pin.html", &tv("pin.html"), &[("<script src=\"palette.js\">", "<script>const Pin=parent.PinHost</script><script src=\"palette.js\">")]);
    p.text("home/saver.html", &tv("saver.html"), &[font]);
    p.text("home/board.js", &tv("board.js"), &[("Type with your TV keyboard", "Type a name"), ("Times use your TV’s time zone", "Times use this PC’s time zone")]);
    p.text("home/library.js", &tv("library.js"), &[
        ("toast('Install '+name+' on your TV first')", "api.getService(name)"),
        ("Update Cove TV to browse", "Update Cove to browse"),
        ("name:'FMHY  ·  fmhy.net'", if store { "name:'Cove Player’s homepage'" } else { "name:'FMHY  ·  fmhy.net'" }),
    ]);
    for f in ["save-format.js", "profiles.js", "artwork.js", "cinema.js", "clubs.js", "dashboard.js", "input.js", "look.js", "objects.js", "palette.js", "playback.js", "settings.js", "shortcuts.js", "sports.js", "styles.js", "verify.js",
        "board.css", "library.css", "look.css", "shortcuts.css", "backgrounds.json", "resume.svg", "sky0.webp", "sky1.webp", "sky2.webp", "sky3.webp"] {
        p.file(&format!("home/{f}"), &tv(f));
    }
    for f in ["bridge.js", "windows.js", "windows.css"] {
        p.file(&format!("home/{f}"), &format!("ui/home/{f}"));
    }
    let art = std::env::var("COVE_ART").unwrap_or(tv("art"));
    println!("cargo:rerun-if-env-changed=COVE_ART");
    assert!(Path::new(&art).join("carina.jpg").is_file(), "The gallery's pictures are missing from {art}. Run windows/get-art.sh first.");
    p.folder("home/art", &art);
    for (id, f) in [("CovePlayer", "web_banner"), ("Boostline", "boostline_banner"), ("Driftline", "driftline_banner")] {
        p.file(&format!("banner/{id}.webp"), &format!("{TV}/res/drawable-nodpi/{f}.webp"));
    }
    p.file("PRIVACY.txt", "ui/home/PRIVACY.txt");
    p.data("NOTICE.txt", &[read("ui/home/NOTICE.txt"), b"\n".to_vec(), read(&tv("credits.txt")), b"\n".to_vec(), read(&tv("lucide-license.txt")), b"\n".to_vec(), read("LIBRARIES.txt")].concat());
    p.end();

    p.begin("PLAYER");
    p.file("player/cove.css", "ui/cove.css");
    p.file("player/keys.js", "ui/keys.js");
    p.file("player/keys.css", "ui/keys.css");
    p.folder("player", "ui/player");
    p.folder("page", "ui/page");
    for f in ["bridge.js", "shield.js"] {
        p.file(&format!("page/{f}"), &format!("{WEB}/play/assets/page/{f}"));
    }
    for f in ["clues.js", "media.js", "feed.js", "player.js"] {
        p.file(&format!("player/{f}"), &format!("{WEB}/main/assets/player/{f}"));
    }
    for f in ["easylist", "easyprivacy"] {
        p.file(&format!("lists/{f}.txt"), &format!("{WEB}/play/assets/lists/{f}.txt"));
    }
    p.file("PRIVACY.txt", "ui/PLAYER-PRIVACY.txt");
    p.data("NOTICE.txt", &[read("ui/PLAYER-NOTICE.txt"), b"\n".to_vec(), read("LIBRARIES.txt")].concat());
    p.end();
    fs::write(p.out.join("assets.rs"), &p.list).unwrap();

    if std::env::var("CARGO_CFG_TARGET_OS").unwrap() == "windows" {
        for (bin, title) in [("Cove", "Cove"), ("CovePlayer", "Cove Player")] {
            let dir = p.out.join(bin);
            fs::create_dir_all(&dir).unwrap();
            println!("cargo:rerun-if-changed=icons/{bin}.ico");
            let mut r = winresource::WindowsResource::new();
            r.set_output_directory(&dir.display().to_string());
            r.set_icon(&format!("icons/{bin}.ico"));
            r.set("FileDescription", title).set("ProductName", title).set("OriginalFilename", &format!("{bin}.exe")).set("InternalName", bin);
            r.set_manifest(MANIFEST);
            r.compile_for(bin).unwrap();
        }
    }
}
const MANIFEST: &str = r#"<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
<trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"><security><requestedPrivileges><requestedExecutionLevel level="asInvoker" uiAccess="false"/></requestedPrivileges></security></trustInfo>
<compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1"><application><supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/></application></compatibility>
<dependency><dependentAssembly><assemblyIdentity type="win32" name="Microsoft.Windows.Common-Controls" version="6.0.0.0" processorArchitecture="*" publicKeyToken="6595b64144ccf1df" language="*"/></dependentAssembly></dependency>
<application xmlns="urn:schemas-microsoft-com:asm.v3"><windowsSettings><dpiAwareness xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">PerMonitorV2</dpiAwareness><longPathAware xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">true</longPathAware></windowsSettings></application>
</assembly>"#;
