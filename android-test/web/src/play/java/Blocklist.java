package tv.cove.browser;

/** Brave's ad-blocking engine, in src/play/rust. One set of rules is in use at a time, and any thread may ask. */
final class Blocklist {
    static{System.loadLibrary("coveblock");}
    static native boolean load(byte[] prepared);
    /** Reads filter lists, uses them, and returns them in the form load takes. */
    static native byte[] build(byte[][] lists,byte[] trusted);
    /** Null lets a request through, "" blocks it, and a data address is what to send instead. */
    static native String check(String url,String page,String kinds);
    static native String page(String url);
    static native String named(String query);
}
