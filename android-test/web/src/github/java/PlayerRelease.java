package tv.cove.browser;

import java.io.*;
import java.util.regex.Pattern;
import java.util.zip.ZipFile;
import org.json.*;

/** Select the browser channel independently of the launcher's GitHub Latest badge. */
final class PlayerRelease {
    static final String REPO="mimmick/Cove";
    static final String API="https://api.github.com/repos/"+REPO+"/releases";
    static final String APP="tv.cove.player";
    static final long MAX_BYTES=200L*1024*1024;
    private static final Pattern VERSION=Pattern.compile("(0|[1-9][0-9]{0,8})([.](0|[1-9][0-9]{0,8})){2}");
    final String version,abi,url,sha;
    final long size;

    private PlayerRelease(String v,String arch,String address,String hash,long length){
        version=v;abi=arch;url=address;sha=hash;size=length;
    }

    static String abi(boolean is64,String[] supported)throws IOException{
        String wanted=is64?"arm64-v8a":"armeabi-v7a";
        for(String a:supported)if(wanted.equals(a))return wanted;
        throw new IOException("No ARM browser build matches this device.");
    }
    static int compare(String a,String b){
        String[] x=a.split("[.]"),y=b.split("[.]");
        for(int i=0;i<3;i++){
            int d=Integer.compare(Integer.parseInt(x[i]),Integer.parseInt(y[i]));
            if(d!=0)return d;
        }
        return 0;
    }
    static final class Index {
        final String current,arch;
        private final boolean beta;
        private boolean published,newer;
        private PlayerRelease best;
        Index(String current,String arch,boolean beta)throws IOException{
            if(current==null||!VERSION.matcher(current).matches())throw new IOException("Unknown installed browser version.");
            this.current=current;this.arch=arch;this.beta=beta;
        }
        /** GitHub lists the newest first, so older pages cannot change the answer. */
        boolean settled(){return published&&(best!=null||!newer);}
        void add(JSONArray page){
            for(int i=0;i<page.length();i++){
                JSONObject r=page.optJSONObject(i);
                if(r==null||r.optBoolean("draft",true)||r.optBoolean("prerelease",true)&&!beta
                        ||r.isNull("published_at")||r.optString("published_at","").isEmpty())continue;
                String tag=r.optString("tag_name","");
                if(!tag.startsWith("player-v"))continue;
                String v=tag.substring("player-v".length());
                if(!VERSION.matcher(v).matches())continue;
                published=true;
                if(compare(v,current)<=0||best!=null&&compare(v,best.version)<=0)continue;
                newer=true;
                String name="CovePlayer-"+v+"-"+arch+".apk";
                String url="https://github.com/"+REPO+"/releases/download/"+tag+"/"+name;
                JSONArray files=r.optJSONArray("assets");
                if(files==null)continue;
                for(int j=0;j<files.length();j++){
                    JSONObject file=files.optJSONObject(j);
                    if(file==null||!"uploaded".equals(file.optString("state"))
                            ||!name.equals(file.optString("name"))||!url.equals(file.optString("browser_download_url")))continue;
                    String hash=file.optString("digest","");
                    long length=file.optLong("size",0);
                    if(length<=0||length>MAX_BYTES||!hash.matches("sha256:[a-fA-F0-9]{64}"))continue;
                    best=new PlayerRelease(v,arch,url,hash.substring(7),length);
                    break;
                }
            }
        }
        PlayerRelease finish()throws IOException{
            if(!published)throw new IOException("No published browser releases found. Try again later.");
            if(newer&&best==null)throw new IOException("A newer release has no verified "+arch+" APK yet. Try again later.");
            return best;
        }
    }
    void checkArchive(File apk,String id,String name,long installed,long candidate,boolean sameSigner)throws IOException{
        if(!APP.equals(id)||!version.equals(name)||candidate<=installed)
            throw new IOException("The downloaded app or version did not match the update.");
        if(!sameSigner)throw new IOException("The browser signing certificate did not match.");
        try(ZipFile zip=new ZipFile(apk)){
            if(zip.getEntry("lib/"+abi+"/libxul.so")==null)throw new IOException("The APK does not match this processor.");
        }
    }
}
