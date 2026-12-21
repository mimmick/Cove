package tv.cove.browser;

import java.io.*;
import java.net.*;
import java.security.*;
import java.util.*;
import org.json.*;

/** One cancellable transfer. Requests are performed only by an explicit user action. */
final class PlayerTransfer {
    static final int PAGE=50,MAX_PAGES=10,MAX_JSON=2*1024*1024;
    private volatile boolean canceled;
    interface Progress { void percent(int n); }
    void cancel(){canceled=true;}
    private void running()throws InterruptedIOException{
        if(canceled||Thread.currentThread().isInterrupted())throw new InterruptedIOException("Canceled.");
    }
    static final class CachedPage {
        final String etag;
        final JSONArray releases;
        CachedPage(String e,JSONArray data){etag=e;releases=data;}
    }
    static final class Cache {
        // Bound memory even in very large repositories. Only page one is kept.
        volatile CachedPage first;
    }

    PlayerRelease check(String version,String abi,Cache cache)throws Exception{
        PlayerRelease.Index result=new PlayerRelease.Index(version,abi);
        for(int i=1;i<=MAX_PAGES;i++){
            running();
            CachedPage old=i==1?cache.first:null;
            CachedPage data=page(i,old);
            if(i==1)cache.first=data;
            result.add(data.releases);
            if(data.releases.length()<PAGE)return result.finish();
        }
        throw new IOException("Too many pages of releases to check safely.");
    }
    private CachedPage page(int number,CachedPage old)throws Exception{
        URL url=new URL(PlayerRelease.API+"?per_page="+PAGE+"&page="+number);
        HttpURLConnection c=connect(url,false);
        try{
            c.setRequestProperty("Accept","application/vnd.github+json");
            if(old!=null&&old.etag!=null)c.setRequestProperty("If-None-Match",old.etag);
            int code=c.getResponseCode();
            if(code==304&&old!=null)return old;
            requireSuccess(code);
            ByteArrayOutputStream out=new ByteArrayOutputStream();
            try(InputStream in=c.getInputStream()){copy(in,out,MAX_JSON,null);}
            return new CachedPage(c.getHeaderField("ETag"),new JSONArray(out.toString("UTF-8")));
        }finally{c.disconnect();}
    }
    private HttpURLConnection connect(URL url,boolean apk)throws IOException{
        running();
        HttpURLConnection c=(HttpURLConnection)url.openConnection();
        c.setConnectTimeout(10000);c.setReadTimeout(apk?25000:12000);
        c.setInstanceFollowRedirects(false);c.setUseCaches(false);
        c.setRequestProperty("User-Agent","Cove-Player-Browser");
        return c;
    }
    private static void requireSuccess(int status)throws IOException{
        if(status==403||status==429)throw new IOException("GitHub is limiting requests. Please try again later.");
        if(status!=200)throw new IOException("GitHub returned HTTP "+status+". Please try again later.");
    }
    static boolean allowed(URL u){
        String host=u.getHost().toLowerCase(Locale.ROOT);
        return "https".equalsIgnoreCase(u.getProtocol())&&(u.getPort()==-1||u.getPort()==443)
            &&u.getUserInfo()==null&&(host.equals("github.com")||host.equals("release-assets.githubusercontent.com")
            ||host.equals("objects.githubusercontent.com")||host.equals("github-releases.githubusercontent.com"));
    }
    void download(PlayerRelease r,File part,Progress progress)throws Exception{
        URL url=new URL(r.url);
        for(int hops=0;hops<5;hops++){
            if(!allowed(url))throw new IOException("Unexpected download destination.");
            HttpURLConnection c=connect(url,true);
            try{
                int status=c.getResponseCode();
                if(status==301||status==302||status==303||status==307||status==308){
                    String to=c.getHeaderField("Location");
                    if(to==null)throw new IOException("Missing download destination.");
                    url=new URL(url,to);continue;
                }
                requireSuccess(status);
                long n=c.getContentLengthLong();
                if(n>=0&&n!=r.size)throw new IOException("The APK download size changed. Check for updates again.");
                try(InputStream in=c.getInputStream();FileOutputStream out=new FileOutputStream(part)){
                    verifyCopy(r,in,out,progress);
                }
                return;
            }finally{c.disconnect();}
        }
        throw new IOException("Too many GitHub redirects.");
    }
    void verifyCopy(PlayerRelease r,InputStream in,OutputStream out,Progress progress)throws Exception{
        MessageDigest md=MessageDigest.getInstance("SHA-256");
        long length=copy(new DigestInputStream(in,md),out,r.size,progress);
        if(length!=r.size)throw new IOException("Incomplete download. Check the connection and retry.");
        StringBuilder hash=new StringBuilder(64);
        for(byte b:md.digest())hash.append(Integer.toHexString((b&255)|256).substring(1));
        if(!r.sha.equalsIgnoreCase(hash.toString()))throw new IOException("The file did not match GitHub's checksum.");
    }
    private long copy(InputStream in,OutputStream out,long max,Progress progress)throws IOException{
        int last=-1;
        long count=0;
        byte[] buf=new byte[65536];
        for(;;){
            running();
            int n=in.read(buf);
            if(n<0)break;
            running();
            count+=n;
            if(count>max)throw new IOException("Response exceeded the expected size.");
            if(out!=null)out.write(buf,0,n);
            int value=(int)(100L*count/max);
            if(progress!=null&&last!=value){last=value;progress.percent(value);}
        }
        return count;
    }
}
