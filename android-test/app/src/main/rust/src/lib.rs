//! JSON work that used to build large Java object trees on small 32-bit heaps.
//! Every entry point returns null when it cannot handle the input, and the
//! caller then uses the original Java path.
pub mod feed;
pub mod title;

use jni::objects::{JByteArray, JClass, JString};
use jni::sys::jstring;
use jni::JNIEnv;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::ptr::null_mut;

fn respond(env: &mut JNIEnv, work: impl FnOnce(&mut JNIEnv) -> Option<String>) -> jstring {
    // A panic must never cross into the VM.
    let text = catch_unwind(AssertUnwindSafe(|| work(env))).ok().flatten();
    match text.map(|t| env.new_string(t)) {
        Some(Ok(s)) => s.into_raw(),
        _ => null_mut(),
    }
}

#[no_mangle]
pub extern "system" fn Java_tv_cove_home_NativeData_title(
    mut env: JNIEnv,
    _class: JClass,
    kind: JString,
    id: JString,
    data: JByteArray,
) -> jstring {
    respond(&mut env, |env| {
        let kind: String = env.get_string(&kind).ok()?.into();
        let id: String = env.get_string(&id).ok()?.into();
        let bytes = env.convert_byte_array(&data).ok()?;
        title::parse(&kind, &id, &bytes)
    })
}

#[no_mangle]
pub extern "system" fn Java_tv_cove_home_NativeData_feed(
    mut env: JNIEnv,
    _class: JClass,
    data: JByteArray,
) -> jstring {
    respond(&mut env, |env| {
        let bytes = env.convert_byte_array(&data).ok()?;
        feed::slim(&bytes)
    })
}
