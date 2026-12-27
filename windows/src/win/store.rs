//! The Microsoft Store: this app's own updates, pages of other apps, and what kind of install this is.
use super::{open, window};
use crate::catalog::encode;
use windows::core::{Interface, HSTRING, PWSTR};
use windows::Services::Store::{StoreContext, StorePackageUpdateState};
use windows::Win32::Foundation::ERROR_SUCCESS;
use windows::Win32::Storage::Packaging::Appx::GetCurrentPackageFamilyName;
use windows::Win32::UI::Shell::IInitializeWithWindow;

/// "Publisher.App_hash" when Windows installed this as a package, as the Store does.
pub fn family() -> Option<String> {
    let mut size = 256;
    let mut name = [0u16; 256];
    let done = unsafe { GetCurrentPackageFamilyName(&mut size, Some(PWSTR(name.as_mut_ptr()))) };
    (done == ERROR_SUCCESS).then(|| String::from_utf16_lossy(&name[..(size as usize).saturating_sub(1)]))
}
/// The Store gives every app of one publisher the same first name and ending, so Cove can work out its other apps' names.
pub fn sibling(own: &str, package: &str) -> Option<String> {
    let (name, hash) = own.rsplit_once('_')?;
    let publisher = name.rsplit_once('.').map(|(p, _)| format!("{p}.")).unwrap_or_default();
    Some(format!("{publisher}{package}_{hash}"))
}
/// Opens the Store page of one of Cove's apps.
pub fn page(package: &str, label: &str) -> bool {
    match family().and_then(|f| sibling(&f, package)) {
        Some(f) => open(&format!("ms-windows-store://pdp/?PFN={f}")),
        None => search(label),
    }
}
pub fn search(words: &str) -> bool {
    open(&format!("ms-windows-store://search/?query={}", encode(words)))
}
fn context() -> windows::core::Result<StoreContext> {
    let c = StoreContext::GetDefault()?;
    // Store dialogs of a desktop app need to know which window they belong to.
    unsafe { c.cast::<IInitializeWithWindow>()?.Initialize(window::main_window())? };
    Ok(c)
}
/// Windows hands its answer over on another thread. Store objects may move between threads.
struct Moved<T>(T);
unsafe impl<T> Send for Moved<T> {}
impl<T> Moved<T> {
    fn take(self) -> T {
        self.0
    }
}
/// Asks the Store for updates to this app and, when there are some, lets Windows ask the person to install them.
/// `say` runs on the window's thread.
pub fn update(quiet: bool, say: impl Fn(&str) + Send + Clone + 'static) {
    let failed = "The Microsoft Store did not answer. Check that you are signed in to it, then try again.";
    let (tell, bad) = (say.clone(), say.clone());
    let started = (|| -> windows::core::Result<()> {
        context()?.GetAppAndOptionalStorePackageUpdatesAsync()?.when(move |found| {
            let found = Moved(found);
            window::post(move || {
                let Ok(list) = found.take() else {
                    if !quiet { tell(failed); }
                    return;
                };
                if list.Size().unwrap_or(0) == 0 {
                    if !quiet { tell("You have the newest version from the Microsoft Store."); }
                    return;
                }
                if quiet {
                    tell("An update is ready in the Microsoft Store. Open Settings and choose Check for updates.");
                    return;
                }
                let say = tell.clone();
                let begun = context().and_then(|c| c.RequestDownloadAndInstallStorePackageUpdatesAsync(&list)).and_then(|work| {
                    work.when(move |r| {
                        let ok = r.and_then(|r| r.OverallState()).is_ok_and(|s| s == StorePackageUpdateState::Completed);
                        window::post(move || if !ok { say("The update was not installed.") });
                    })
                });
                if begun.is_err() {
                    tell(failed);
                }
            });
        })
    })();
    if started.is_err() && !quiet {
        bad(failed);
    }
}
/// Opens or closes with the package, so a shortcut is not needed.
pub fn activate(id: &str, arguments: &str) -> bool {
    use windows::Win32::System::Com::{CoCreateInstance, CLSCTX_LOCAL_SERVER};
    use windows::Win32::UI::Shell::{ApplicationActivationManager, IApplicationActivationManager, AO_NONE};
    unsafe {
        CoCreateInstance::<_, IApplicationActivationManager>(&ApplicationActivationManager, None, CLSCTX_LOCAL_SERVER)
            .and_then(|m| {
                let _ = windows::Win32::System::Com::CoAllowSetForegroundWindow(&m, None);
                m.ActivateApplication(&HSTRING::from(id), &HSTRING::from(arguments), AO_NONE)
            })
            .is_ok()
    }
}
