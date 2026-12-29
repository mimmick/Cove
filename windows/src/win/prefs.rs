//! Settings in one small file. Changes are written shortly after they are made, and whole or not at all.
use serde_json::{Map, Value};
use std::path::{Path, PathBuf};
use std::sync::mpsc::{channel, RecvTimeoutError, Sender};
use std::sync::{Arc, Mutex};
use std::time::Duration;

pub struct Prefs {
    values: Arc<Mutex<Map<String, Value>>>,
    changed: Sender<Option<Sender<bool>>>,
}
pub fn write(path: &Path, data: &[u8]) -> std::io::Result<()> {
    use std::io::Write;
    let part = path.with_extension("part");
    let mut f = std::fs::File::create(&part)?;
    f.write_all(data)?;
    f.sync_all()?;
    drop(f);
    std::fs::rename(part, path)
}
impl Prefs {
    pub fn open(path: PathBuf) -> Prefs {
        let old = std::fs::read(&path).ok();
        let read = old.as_deref().and_then(|d| serde_json::from_slice::<Map<String, Value>>(d).ok());
        if old.is_some() && read.is_none() {
            // Keep a file that cannot be read, rather than writing over it.
            let _ = std::fs::rename(&path, path.with_extension("damaged"));
        }
        let values = Arc::new(Mutex::new(read.unwrap_or_default()));
        let (changed, wait) = channel::<Option<Sender<bool>>>();
        let all = values.clone();
        std::thread::spawn(move || {
            while let Ok(mut done) = wait.recv() {
                while done.is_none() {
                    match wait.recv_timeout(Duration::from_millis(250)) {
                        Ok(d) => done = d,
                        Err(RecvTimeoutError::Timeout) => break,
                        Err(RecvTimeoutError::Disconnected) => break,
                    }
                }
                let data = all.lock().map(|v| serde_json::to_vec(&*v).unwrap_or_default()).unwrap_or_default();
                let saved = !data.is_empty() && write(&path, &data).is_ok();
                if let Some(d) = done {
                    let _ = d.send(saved);
                }
            }
        });
        Prefs { values, changed }
    }
    pub fn get(&self, key: &str) -> Value {
        self.values.lock().ok().and_then(|v| v.get(key).cloned()).unwrap_or(Value::Null)
    }
    pub fn text(&self, key: &str, or: &str) -> String {
        self.values.lock().ok().and_then(|v| v.get(key)?.as_str().map(str::to_owned))
            .unwrap_or_else(|| or.to_owned())
    }
    pub fn flag(&self, key: &str, or: bool) -> bool {
        self.get(key).as_bool().unwrap_or(or)
    }
    pub fn number(&self, key: &str) -> i64 {
        self.get(key).as_i64().unwrap_or(0)
    }
    /// Read an array in place. The callback must not re-enter Prefs.
    pub fn with_array<T>(&self, key: &str, read: impl FnOnce(&[Value]) -> T) -> T {
        let Ok(values) = self.values.lock() else { return read(&[]) };
        read(values.get(key).and_then(Value::as_array).map(Vec::as_slice).unwrap_or_default())
    }
    /// Null removes the setting.
    pub fn set(&self, key: &str, value: impl Into<Value>) {
        let value = value.into();
        if let Ok(mut all) = self.values.lock() {
            if value.is_null() { all.remove(key); } else { all.insert(key.into(), value); }
        }
        let _ = self.changed.send(None);
    }
    /// Change a related group in one snapshot, so active profile and list cannot
    /// be written as separate settings.
    pub fn set_many(&self, values: Vec<(&str, Value)>) {
        if let Ok(mut all) = self.values.lock() {
            for (key,value) in values {
                if value.is_null() { all.remove(key); } else { all.insert(key.into(),value); }
            }
        }
        let _ = self.changed.send(None);
    }
    /// Waits until everything is on disk.
    pub fn flush(&self) -> bool {
        let (done, wait) = channel();
        if self.changed.send(Some(done)).is_ok() {
            wait.recv_timeout(Duration::from_secs(3)).unwrap_or(false)
        } else { false }
    }
}
