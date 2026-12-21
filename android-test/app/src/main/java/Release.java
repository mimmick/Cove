package tv.cove.home;

import org.json.*;
import java.io.*;
import java.net.*;
import java.security.*;
import java.util.*;

/** One pass over the public release list, with independent app and browser versions. */
final class Release {
    final String tag,url,sha256,abi;
    final long size;
    boolean browser(){return abi!=null;}
    Release(String t,String u,long n,String digest,String arch){tag=t;url=u;size=n;sha256=digest;abi=arch;}
    static boolean valid(String repo){
        return repo.matches("[a-zA-Z0-9][a-zA-Z0-9-]{0,38}/[a-zA-Z0-9_.-]{1,100}") &&
            !repo.endsWith("/.") && !repo.endsWith("/..");
    }
    static int[] version(String s)throws IOException{
        if(s==null||!s.matches("v?[0-9]{1,9}([.][0-9]{1,9}){1,2}"))throw new IOException("Invalid app version.");
        String[] parts=s.replace("v","").split("[.]");
        return new int[]{Integer.parseInt(parts[0]),Integer.parseInt(parts[1]),parts.length==3?Integer.parseInt(parts[2]):0};
    }
    static boolean newer(String a,String b)throws IOException{
        int[] x=version(a),y=version(b);
        for(int i=0;i<3;i++)if(x[i]!=y[i])return x[i]>y[i];
        return false;
    }
    static boolean stable(JSONObject r){
        return r!=null&&!r.optBoolean("draft",true)&&!r.optBoolean("prerelease",true)
            &&!r.isNull("published_at")&&!r.optString("published_at","").isEmpty();
    }
    private static Release asset(JSONObject r,String repo,String v,String abi){
        JSONArray files=r.optJSONArray("assets");
        if(files==null)return null;
        String tag=r.optString("tag_name"),expected=abi==null?"Cove-"+v+".apk":"CovePlayer-"+v+"-"+abi+".apk";
        for(int i=0;i<files.length();i++){
            JSONObject f=files.optJSONObject(i);
            if(f==null||!"uploaded".equals(f.optString("state")))continue;
            String name=f.optString("name"),hash=f.optString("digest","");
            if(!name.equals(expected)&&!(abi==null&&(name.equals("Cove.apk")||name.equals("Cove-v"+v+".apk"))))continue;
            String url="https://github.com/"+repo+"/releases/download/"+tag+"/"+name;
            long n=f.optLong("size",0);
            if(!url.equalsIgnoreCase(f.optString("browser_download_url"))||n<=0||
                n>(abi==null?100L:200L)*1024*1024||!hash.matches("sha256:[0-9a-fA-F]{64}"))continue;
            return new Release(v,url,n,hash.substring(7),abi);
        }
        return null;
    }
    static final class Catalog {
        final String repo,homePrefix,installed,playerVersion,arch;
        Release home,player;
        java.util.List<Release> history;
        boolean homeSeen,playerSeen,homeIncomplete,playerIncomplete;
        Catalog(String repo,String prefix,String installed,String playerVersion,String arch){
            this.repo=repo;this.homePrefix=prefix;this.installed=installed;this.playerVersion=playerVersion;this.arch=arch;
        }
        void add(JSONArray page)throws IOException{
            for(int i=0;i<page.length();i++){
                JSONObject r=page.optJSONObject(i);
                if(!stable(r))continue;
                String tag=r.optString("tag_name","");
                boolean web=tag.startsWith("player-v");
                if(web&&arch==null)continue;
                String prefix=web?"player-v":homePrefix;
                if(!tag.startsWith(prefix))continue;
                String v=tag.substring(prefix.length());
                if(!v.matches("[0-9]{1,9}[.][0-9]{1,9}[.][0-9]{1,9}"))continue;
                if(web)playerSeen=true;else homeSeen=true;
                if(history!=null){
                    Release option=asset(r,repo,v,web?arch:null);
                    if(option!=null)history.add(option);
                }
                String current=web?playerVersion:installed;
                Release best=web?player:home;
                if(current!=null&&!newer(v,current)||best!=null&&!newer(v,best.tag))continue;
                Release candidate=asset(r,repo,v,web?arch:null);
                if(candidate==null){
                    if(web)playerIncomplete=true;else homeIncomplete=true;
                }else if(web)player=candidate;
                else home=candidate;
            }
        }
        boolean actionable(boolean manual){
            return home!=null||player!=null&&(manual||playerVersion!=null);
        }
        String summary(){
            String h=home!=null?installed+" → "+home.tag:homeIncomplete?"No compatible download":
                !homeSeen?installed+" · No releases found":installed+" · Up to date";
            String b=arch==null?"Unsupported device":player!=null?(playerVersion==null?"Install "+player.tag:playerVersion+" → "+player.tag):
                playerIncomplete?"No verified "+arch+" download":!playerSeen?"No releases found":
                playerVersion==null?"Not installed":playerVersion+" · Up to date";
            return "Cove TV   "+h+"\nCove Player Browser   "+b;
        }
    }
    static final class Cache {String url,etag;JSONArray first;}
    interface Progress{void update(int amount);}
    static final class Transfer {
        volatile boolean canceled;
        void stop(){canceled=true;}
        private void guard()throws InterruptedIOException{
            if(canceled||Thread.currentThread().isInterrupted())throw new InterruptedIOException("Canceled.");
        }
        private HttpURLConnection connect(URL url,boolean apk)throws IOException{
            guard();
            HttpURLConnection c=(HttpURLConnection)url.openConnection();
            c.setInstanceFollowRedirects(false);
            c.setUseCaches(false);
            c.setRequestProperty("User-Agent","Cove-TV");
            c.setConnectTimeout(10000);c.setReadTimeout(apk?25000:14000);
            return c;
        }
        private void ok(int status)throws IOException{
            if(status==403||status==429)throw new IOException("GitHub is limiting requests. Try again later.");
            if(status!=200)throw new IOException("GitHub returned "+status+". Try again later.");
        }
        void load(Catalog catalog,Cache cache)throws Exception{
            if(!valid(catalog.repo))throw new IOException("Check the GitHub repository name.");
            for(int page=1;page<=10;page++){
                String api="https://api.github.com/repos/"+catalog.repo+"/releases?per_page=50&page="+page;
                HttpURLConnection c=connect(new URL(api),false);
                try{
                    c.setRequestProperty("Accept","application/vnd.github+json");
                    boolean reuse=page==1&&api.equals(cache.url)&&cache.etag!=null&&cache.first!=null;
                    if(reuse)c.setRequestProperty("If-None-Match",cache.etag);
                    int status=c.getResponseCode();
                    JSONArray entries;
                    if(status==304&&reuse)entries=cache.first;
                    else{
                        ok(status);
                        ByteArrayOutputStream out=new ByteArrayOutputStream();
                        try(InputStream in=c.getInputStream()){copy(in,out,2097152,null);}
                        entries=new JSONArray(out.toString("UTF-8"));
                        if(page==1){cache.url=api;cache.etag=c.getHeaderField("ETag");cache.first=entries;}
                    }
                    catalog.add(entries);
                    if(entries.length()<50)return;
                }finally{c.disconnect();}
            }
            throw new IOException("Too many release pages.");
        }
        static boolean allowed(URL u){
            String h=u.getHost().toLowerCase(Locale.ROOT);
            return "https".equals(u.getProtocol())&&u.getUserInfo()==null&&(u.getPort()==-1||u.getPort()==443)
                &&(h.equals("github.com")||h.equals("release-assets.githubusercontent.com")
                ||h.equals("github-releases.githubusercontent.com")||h.equals("objects.githubusercontent.com"));
        }
        void download(Release r,File part,Progress progress)throws Exception{
            URL url=new URL(r.url);
            for(int hop=0;hop<5;hop++){
                if(!allowed(url))throw new IOException("Unexpected update host.");
                HttpURLConnection c=connect(url,true);
                try{
                    int s=c.getResponseCode();
                    if(s==301||s==302||s==303||s==307||s==308){
                        String redirect=c.getHeaderField("Location");
                        if(redirect==null)throw new IOException("Missing download address.");
                        url=new URL(url,redirect);continue;
                    }
                    ok(s);
                    try(InputStream in=c.getInputStream();OutputStream out=new FileOutputStream(part)){
                        verifyCopy(r,in,out,progress);
                    }
                    return;
                }finally{c.disconnect();}
            }
            throw new IOException("Too many download redirects.");
        }
        void verifyCopy(Release r,InputStream in,OutputStream out,Progress progress)throws Exception{
            MessageDigest hash=MessageDigest.getInstance("SHA-256");
            long bytes=copy(new DigestInputStream(in,hash),out,r.size,progress);
            if(bytes!=r.size)throw new IOException("Incomplete download.");
            if(!r.sha256.equalsIgnoreCase(hex(hash.digest())))throw new IOException("Download checksum mismatch.");
        }
        private long copy(InputStream in,OutputStream out,long limit,Progress progress)throws IOException{
            long count=0;int last=-1;
            byte[] buffer=new byte[65536];
            for(;;){
                guard();
                int n=in.read(buffer);
                if(n==-1)break;
                guard();
                if((count+=n)>limit)throw new IOException("Response larger than expected.");
                if(out!=null)out.write(buffer,0,n);
                int percent=(int)(100*count/limit);
                if(progress!=null&&last!=percent){progress.update(percent);last=percent;}
            }
            return count;
        }
    }
    static String hex(byte[] data){
        StringBuilder text=new StringBuilder();
        for(byte b:data)text.append(Integer.toHexString((b&255)|256).substring(1));
        return text.toString();
    }
}
