package tv.cove.home;

import org.json.*;
import java.io.*;
import java.net.*;
import java.security.*;
import java.util.*;

/** One pass over the public release list, with independent app and browser versions. */
final class Release {
    /** Each app Cove can install, with its own release tags and version numbers. */
    static final class App {
        static final App HOME=new App("Cove TV","Cove",100,null),PLAYER=new App("Cove Player Browser","CovePlayer",200,null);
        static final List<App> GAMES,ALL;
        static{
            List<App> games=new ArrayList<>();
            for(GamePackage game:GamePackage.ALL)games.add(new App(game.name,game.name,100,game));
            GAMES=Collections.unmodifiableList(games);
            List<App> all=new ArrayList<>(Arrays.asList(HOME,PLAYER));
            all.addAll(games);
            ALL=Collections.unmodifiableList(all);
        }
        final String label,file;
        final long limit;
        /** Set only for games. */
        final GamePackage game;
        private App(String label,String file,int megabytes,GamePackage game){
            this.label=label;this.file=file;limit=megabytes*1024L*1024;this.game=game;
        }
        String file(String version,String abi){return file+"-"+version+(this==HOME?"":"-"+abi)+".apk";}
    }
    final App app;
    final String tag,url,sha256,abi;
    final long size;
    /** A GitHub pre-release. */
    final boolean beta;
    /** The browser made for Google Play. */
    final boolean play;
    Release(App kind,String t,String u,long n,String digest,String arch,boolean beta,boolean play){
        app=kind;tag=t;url=u;size=n;sha256=digest;abi=arch;this.beta=beta;this.play=play;
    }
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
    static boolean published(JSONObject r){
        return r!=null&&!r.optBoolean("draft",true)&&!r.isNull("published_at")&&!r.optString("published_at","").isEmpty();
    }
    private static Release asset(JSONObject r,String repo,String v,Track track){
        JSONArray files=r.optJSONArray("assets");
        if(files==null)return null;
        App app=track.app;
        String tag=r.optString("tag_name"),expected=track.file(v);
        for(int i=0;i<files.length();i++){
            JSONObject f=files.optJSONObject(i);
            if(f==null||!"uploaded".equals(f.optString("state")))continue;
            String name=f.optString("name"),hash=f.optString("digest","");
            if(!name.equals(expected)&&!(app==App.HOME&&(name.equals("Cove.apk")||name.equals("Cove-v"+v+".apk"))))continue;
            String url="https://github.com/"+repo+"/releases/download/"+tag+"/"+name;
            long n=f.optLong("size",0);
            if(!url.equalsIgnoreCase(f.optString("browser_download_url"))||n<=0||
                n>app.limit||!hash.matches("sha256:[0-9a-fA-F]{64}"))continue;
            return new Release(app,v,url,n,hash.substring(7),track.abi,r.optBoolean("prerelease",true),track.play);
        }
        return null;
    }
    /** The newest usable release of one app. */
    static final class Track {
        final App app;
        final String prefix,installed,abi;
        Release next;
        boolean seen,incomplete;
        /** Pre-releases count too. */
        boolean beta;
        /** Which browser to look for, and whether that is not the one installed. */
        boolean play,swap;
        Track(App app,String prefix,String installed,String abi){this.app=app;this.prefix=prefix;this.installed=installed;this.abi=abi;}
        boolean supported(){return app==App.HOME||abi!=null;}
        String file(String v){return play?"CovePlayer-Play-"+v+"-"+abi+".apk":app.file(v,abi);}
        /** Android accepts the same version again, which is how one browser replaces the other, but never an older one. */
        private boolean fits(String v)throws IOException{
            return installed==null||newer(v,installed)||swap&&!newer(installed,v);
        }
        static String edition(boolean play){return play?"Google Play":"GitHub";}
        String summary(){
            String text=!supported()?"Unsupported device":
                next!=null?(installed==null?"Install "+next.tag:(swap?edition(!play)+" ":"")+installed+" → "+(swap?edition(play)+" ":"")+next.tag)+(next.beta?" beta":""):
                swap?"No "+edition(play)+" version to switch to yet":
                incomplete?(app==App.HOME?"No compatible download":"No verified "+abi+" download"):
                !seen?(app==App.HOME?installed+" · No releases found":"No releases found"):
                installed==null?"Not installed":installed+" · Up to date";
            return app.label+"   "+text;
        }
    }
    static final class Catalog {
        final String repo;
        final Track home,player;
        final List<Track> games;
        private final List<Track> tracks;
        java.util.List<Release> history;
        Catalog(String repo,Track home,Track player,List<Track> games){
            this.repo=repo;this.home=home;this.player=player;this.games=games;
            tracks=new ArrayList<>(Arrays.asList(home,player));tracks.addAll(games);
        }
        Track track(App app){
            for(Track t:tracks)if(t.app==app)return t;
            throw new IllegalArgumentException(app.label);
        }
        /** GitHub lists the newest first, so older pages cannot change an answer. Only a version list needs them. */
        boolean settled(){
            if(history!=null)return false;
            for(Track t:tracks)if(t.supported()&&(!t.seen||t.incomplete&&t.next==null))return false;
            return true;
        }
        void add(JSONArray page)throws IOException{
            for(int i=0;i<page.length();i++){
                JSONObject r=page.optJSONObject(i);
                if(!published(r))continue;
                String tag=r.optString("tag_name","");
                Track track=null;
                for(Track t:tracks)if(tag.startsWith(t.prefix))track=t;
                if(track==null||!track.supported()||r.optBoolean("prerelease",true)&&!track.beta)continue;
                String v=tag.substring(track.prefix.length());
                if(!v.matches("[0-9]{1,9}[.][0-9]{1,9}[.][0-9]{1,9}"))continue;
                track.seen=true;
                if(history!=null){
                    Release option=asset(r,repo,v,track);
                    if(option!=null)history.add(option);
                }
                if(!track.fits(v)||track.next!=null&&!newer(v,track.next.tag))continue;
                Release candidate=asset(r,repo,v,track);
                if(candidate==null)track.incomplete=true;
                else track.next=candidate;
            }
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
            int size=catalog.history==null?30:100;
            for(int page=1;page<=10;page++){
                String api="https://api.github.com/repos/"+catalog.repo+"/releases?per_page="+size+"&page="+page;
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
                    if(entries.length()<size||catalog.settled())return;
                }finally{c.disconnect();}
            }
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
