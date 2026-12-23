package tv.cove.home;

/** Rust JSON helpers. A null result means the caller must use its Java path. */
final class NativeData {
    private static boolean ready;
    static{try{System.loadLibrary("covedata");ready=true;}catch(UnsatisfiedLinkError ignored){}}
    private static native String title(String type,String id,byte[] response);
    private static native String feed(byte[] response);
    static String parseTitle(String type,String id,byte[] response){return ready?title(type,id,response):null;}
    static String slimFeed(byte[] response){return ready?feed(response):null;}
}
