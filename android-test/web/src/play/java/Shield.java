package tv.cove.browser;

import tv.cove.input.Popup;
import android.app.AlertDialog;
import android.content.*;
import android.os.*;
import android.text.InputType;
import android.webkit.*;
import android.widget.*;
import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.concurrent.*;

/** The built-in ad blocker: its lists, its settings, and the answer for each request. */
final class Shield {
    private static final class Source {
        final String id,name,note,url;
        final boolean start,trusted;
        Source(String id,String name,String note,String url,boolean start,boolean trusted){this.id=id;this.name=name;this.note=note;this.url=url;this.start=start;this.trusted=trusted;}
    }
    private static final String UBLOCK="https://ublockorigin.github.io/uAssetsCDN/filters/";
    // uBlock's own lists are GPL, so they do not ship with the app. The person turns them on, and they come from uBlock.
    private static final Source[] SOURCES={
        new Source("easylist","EasyList","Ads","https://easylist.to/easylist/easylist.txt",true,false),
        new Source("easyprivacy","EasyPrivacy","Trackers","https://easylist.to/easylist/easyprivacy.txt",true,false),
        new Source("urlhaus","URLhaus","Malicious domains","https://malware-filter.gitlab.io/malware-filter/urlhaus-filter-domains-online.txt",true,false),
        new Source("ublock-filters","uBlock filters","Ads",UBLOCK+"filters.min.txt",false,true),
        new Source("ublock-privacy","uBlock filters","Privacy",UBLOCK+"privacy.min.txt",false,true),
        new Source("ublock-badware","uBlock filters","Badware",UBLOCK+"badware.min.txt",false,true),
        new Source("ublock-quick","uBlock filters","Quick fixes",UBLOCK+"quick-fixes.min.txt",false,true),
        new Source("ublock-unbreak","uBlock filters","Unbreak",UBLOCK+"unbreak.min.txt",false,true)
    };
    private static final long FRESH=4L*24*60*60*1000;
    private static final int LARGEST=12*1024*1024;
    private static Shield only;
    static synchronized Shield get(Context c){return only==null?only=new Shield(c.getApplicationContext()):only;}

    private final Context app;
    private final SharedPreferences saved;
    private final File dir;
    private final Handler main=new Handler(Looper.getMainLooper());
    private final ExecutorService worker=Executors.newSingleThreadExecutor(r->new Thread(()->{
        android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND);r.run();
    },"CoveLists"));
    private final CountDownLatch ready=new CountDownLatch(1);
    private volatile boolean on,usable;
    private volatile Set<String> open;
    // Sites opened anyway after a warning, until the app closes.
    private final Set<String> passed=ConcurrentHashMap.newKeySet();
    private boolean prepared,updating;

    private Shield(Context c){
        app=c;saved=c.getSharedPreferences("shield",0);dir=new File(c.getFilesDir(),"lists");
        on=saved.getBoolean("on",true);open=new HashSet<>(saved.getStringSet("open",Collections.emptySet()));
    }
    boolean on(){return on;}
    boolean usable(){return usable;}
    private boolean uses(Source s){return saved.getBoolean("list."+s.id,s.start);}

    /** Gets the rules ready. Calls back on the main thread. */
    void prepare(Runnable done){
        if(prepared){if(ready.getCount()==0)main.post(done);else worker.execute(()->main.post(done));return;}
        prepared=true;
        // The first page waits for this, so it does not run at the low priority of an update.
        worker.execute(()->{
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_FOREGROUND);
            try{
                byte[] data=stamp().equals(saved.getString("built",""))?read(new File(dir,"rules.dat")):null;
                usable=data!=null&&Blocklist.load(data);
                if(!usable)build();
            }catch(Throwable e){android.util.Log.e("CoveShield","Could not prepare the lists",e);}
            finally{
                ready.countDown();main.post(done);
                android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND);
            }
        });
    }
    /** Changes with the app, the chosen lists, their contents and the person's own filters. */
    private String stamp(){
        StringBuilder s=new StringBuilder();
        try{android.content.pm.PackageInfo p=app.getPackageManager().getPackageInfo(app.getPackageName(),0);s.append(p.versionCode).append('/').append(p.lastUpdateTime);}
        catch(android.content.pm.PackageManager.NameNotFoundException impossible){}
        for(Source l:SOURCES)if(uses(l))s.append('|').append(l.id).append(new File(dir,l.id+".txt").lastModified());
        return s.append('|').append(saved.getString("own","").hashCode()).toString();
    }
    private void build()throws IOException{
        String stamp=stamp();
        List<byte[]> lists=new ArrayList<>();ByteArrayOutputStream trusted=new ByteArrayOutputStream();
        for(Source l:SOURCES){
            if(!uses(l))continue;
            byte[] text=read(new File(dir,l.id+".txt"));
            if(text==null)try(InputStream in=app.getAssets().open("lists/"+l.id+".txt")){text=all(in);}
            catch(FileNotFoundException notShipped){continue;}
            lists.add(text);trusted.write(l.trusted?1:0);
        }
        lists.add(saved.getString("own","").getBytes(StandardCharsets.UTF_8));trusted.write(1);
        byte[] data=Blocklist.build(lists.toArray(new byte[0][]),trusted.toByteArray());
        usable=data!=null;
        if(data!=null){write(new File(dir,"rules.dat"),data);saved.edit().putString("built",stamp).apply();}
    }
    private static byte[] all(InputStream in)throws IOException{
        ByteArrayOutputStream out=new ByteArrayOutputStream(1<<20);byte[] part=new byte[65536];
        for(int n;(n=in.read(part))>0;){out.write(part,0,n);if(out.size()>LARGEST)throw new IOException("List too large");}
        return out.toByteArray();
    }
    private static byte[] read(File f){
        if(!f.isFile())return null;
        try(DataInputStream in=new DataInputStream(new FileInputStream(f))){byte[] b=new byte[(int)f.length()];in.readFully(b);return b;}
        catch(IOException e){return null;}
    }
    // Written beside the old file first, so a TV that loses power keeps a whole one.
    private void write(File f,byte[] data)throws IOException{
        dir.mkdirs();
        File part=new File(dir,f.getName()+".part");
        try(FileOutputStream out=new FileOutputStream(part)){out.write(data);out.getFD().sync();}
        if(!part.renameTo(f))throw new IOException("Could not save "+f.getName());
    }

    /** A quiet check, at most once every four days. */
    void refresh(){if(on&&System.currentTimeMillis()-saved.getLong("checked",0)>FRESH)update(null);}
    private interface Updated { void done(int changed,String failed); }
    private void update(Updated after){
        if(updating){if(after!=null)Toast.makeText(app,"Lists are already updating.",Toast.LENGTH_LONG).show();return;}
        updating=true;
        worker.execute(()->{
            int changed=0;List<String> failed=new ArrayList<>();
            for(Source l:SOURCES)if(uses(l))try{if(download(l))changed++;}catch(IOException e){failed.add(l.name+" ("+l.note+")");}
            if(changed>0)try{build();}catch(IOException|RuntimeException e){failed.add("applying filters");}
            if(failed.isEmpty())saved.edit().putLong("checked",System.currentTimeMillis()).apply();
            int c=changed;String f=android.text.TextUtils.join(", ",failed);
            main.post(()->{updating=false;if(after!=null)after.done(c,f);});
        });
    }
    private boolean download(Source l)throws IOException{
        File file=new File(dir,l.id+".txt");
        HttpURLConnection c=(HttpURLConnection)new URL(l.url).openConnection();
        try{
            c.setConnectTimeout(12000);c.setReadTimeout(20000);c.setRequestProperty("User-Agent","CovePlayer");
            String key="tag."+(l.id.equals("urlhaus")?"urlhaus-domains":l.id);
            String tag=saved.getString(key,null);
            if(tag!=null&&file.isFile())c.setRequestProperty("If-None-Match",tag);
            int status=c.getResponseCode();
            if(status==304)return false;
            if(status!=200)throw new IOException("Status "+status);
            byte[] text;
            try(InputStream in=c.getInputStream()){text=all(in);}
            if(l.id.equals("urlhaus")){
                String data=new String(text,StandardCharsets.UTF_8);
                if(!data.startsWith("# Title: Online Malicious Domains"))throw new IOException("Wrong domain list");
                java.util.regex.Pattern domain=java.util.regex.Pattern.compile("[a-zA-Z0-9-]{1,63}(?:\\.[a-zA-Z0-9-]{1,63})+");
                StringBuilder rules=new StringBuilder("! URLhaus domains\n");
                int count=0;
                for(String line:data.split("\n")){
                    String host=line.trim();
                    if(host.length()>253||!domain.matcher(host).matches())continue;
                    rules.append("||").append(host).append("^\n");count++;
                }
                if(count<10)throw new IOException("Incomplete domain list");
                text=rules.toString().getBytes(StandardCharsets.UTF_8);
            }
            // A sign-in page of a hotel or an error page is not a list.
            String head=new String(text,0,Math.min(text.length,400),StandardCharsets.UTF_8).trim();
            if(text.length<200||!(head.startsWith("!")||head.startsWith("[Adblock"))||head.contains("<html"))throw new IOException("Not a filter list");
            write(file,text);
            saved.edit().putString(key,c.getHeaderField("ETag")).apply();
            return true;
        }finally{c.disconnect();}
    }

    static String host(String url){
        if(url==null)return "";
        String h=android.net.Uri.parse(url).getHost();
        return h==null?"":h.toLowerCase(Locale.ROOT);
    }
    /** The person turned blocking off for this site. */
    boolean open(String url){
        Set<String> sites=open;
        if(sites.isEmpty())return false;
        for(String h=host(url);!h.isEmpty();h=h.indexOf('.')<0?"":h.substring(h.indexOf('.')+1))if(sites.contains(h))return true;
        return false;
    }
    private boolean works(String top){
        if(!on||open(top))return false;
        try{return ready.await(15,TimeUnit.SECONDS)&&usable;}
        catch(InterruptedException e){Thread.currentThread().interrupt();return false;}
    }
    String page(String url,String top){return works(top)?Blocklist.page(url):null;}
    String named(String query){return usable?Blocklist.named(query):"";}
    boolean popup(String url,String top){return works(top)&&Blocklist.check(url,top,"popup")!=null;}
    void pass(String url){passed.add(host(url));}

    /** WebView does not say what a request is for, so this goes by what it asks to receive and its file name. */
    static String kinds(String accept,String path){
        String a=accept==null?"":accept.toLowerCase(Locale.ROOT);
        if(a.startsWith("text/css"))return "stylesheet";
        if(a.startsWith("text/html"))return "subdocument";
        if(a.startsWith("image/"))return "image";
        String p=path==null?"":path.toLowerCase(Locale.ROOT);
        String end=p.substring(p.lastIndexOf('.')+1);
        switch(end){
            case "js":case "mjs":return "script,xmlhttprequest";
            case "css":return "stylesheet";
            case "woff":case "woff2":case "ttf":case "otf":return "font";
            case "png":case "jpg":case "jpeg":case "gif":case "webp":case "svg":case "avif":case "ico":return "image";
            case "mp4":case "webm":case "m4v":case "mp3":case "m4a":case "aac":case "ogg":return "media,xmlhttprequest";
            case "m3u8":case "mpd":case "ts":case "m4s":case "json":case "vtt":return "xmlhttprequest,media";
            default:return "script,xmlhttprequest,media";
        }
    }
    /** Null lets the request go on. */
    WebResourceResponse answer(WebResourceRequest r,String top){
        String url=r.getUrl().toString();
        if(!url.startsWith("http"))return null;
        Map<String,String> headers=r.getRequestHeaders();
        if(r.isForMainFrame()){
            if(!works(url)||passed.contains(host(url))||Blocklist.check(url,url,"document")==null)return null;
            return warning(url);
        }
        if(!works(top))return null;
        String from=header(headers,"Referer");
        String hit=Blocklist.check(url,from!=null&&from.startsWith("http")?from:top,kinds(header(headers,"Accept"),r.getUrl().getPath()));
        if(hit==null)return null;
        Map<String,String> sent=new HashMap<>();
        String origin=header(headers,"Origin");
        sent.put("Access-Control-Allow-Origin",origin==null?"*":origin);
        if(origin!=null)sent.put("Access-Control-Allow-Credentials","true");
        sent.put("Cache-Control","no-store");
        if(hit.isEmpty())return new WebResourceResponse("text/plain","utf-8",403,"Blocked",sent,new ByteArrayInputStream(new byte[0]));
        int comma=hit.indexOf(',');
        String type=hit.substring(5,hit.indexOf(';'));
        byte[] body=android.util.Base64.decode(hit.substring(comma+1),android.util.Base64.DEFAULT);
        return new WebResourceResponse(type,type.startsWith("text/")||type.endsWith("javascript")?"utf-8":null,200,"OK",sent,new ByteArrayInputStream(body));
    }
    private static String header(Map<String,String> all,String name){
        if(all!=null)for(Map.Entry<String,String> h:all.entrySet())if(name.equalsIgnoreCase(h.getKey()))return h.getValue();
        return null;
    }
    static final String GO="cove-go:";
    private WebResourceResponse warning(String url){
        String safe=android.text.TextUtils.htmlEncode(host(url));
        String html="<!DOCTYPE html><meta name=viewport content='width=device-width'><title>Page blocked</title>"
            +"<style>body{margin:0;min-height:100vh;display:grid;place-content:center;justify-items:center;gap:18px;background:#101e32;color:#efe8ff;font:19px sans-serif;text-align:center;padding:24px;box-sizing:border-box}a{color:#092435;background:#8ff0e4;border-radius:12px;padding:14px 24px;text-decoration:none}</style>"
            +"<h1 style='margin:0;font-size:28px'>This page was blocked</h1><div>A filter list warns about <b>"+safe+"</b>.</div><a href='"+GO+"'>Open it anyway</a>";
        return new WebResourceResponse("text/html","utf-8",200,"OK",Collections.singletonMap("Cache-Control","no-store"),new ByteArrayInputStream(html.getBytes(StandardCharsets.UTF_8)));
    }

    interface Answer { void is(boolean yes); }
    /** Asks away from the main thread, which must not wait for the lists. */
    static void run(Callable<Boolean> question,Answer then){
        Handler main=new Handler(Looper.getMainLooper());
        AsyncTask.THREAD_POOL_EXECUTOR.execute(()->{
            boolean yes=false;
            try{yes=question.call();}catch(Exception e){}
            boolean answer=yes;main.post(()->then.is(answer));
        });
    }

    // Settings
    private void rebuild(BrowserActivity a,String said){
        Toast.makeText(app,"Applying…",Toast.LENGTH_SHORT).show();
        worker.execute(()->{
            String text=said;
            try{build();}catch(IOException|RuntimeException e){text="Could not apply the lists.";}
            String result=text;main.post(()->applied(a,result));
        });
    }
    private void applied(BrowserActivity a,String text){
        if(a.gone())return;
        paint(a);a.message(text);
        if(a.active&&Address.web(a.url))a.engine.reload();
    }
    void paint(BrowserActivity a){a.shield.setText(Edition.BLOCKER+(!usable?" · Check":on?" · On":" · Off"));}
    void options(BrowserActivity a){
        String site=Address.web(a.url)&&a.active?host(a.url).replaceFirst("^www[.]",""):"";
        boolean allowed=!site.isEmpty()&&open(a.url);
        List<String> rows=new ArrayList<>();List<Runnable> acts=new ArrayList<>();
        rows.add("Filter lists");acts.add(()->lists(a));
        rows.add("My filters");acts.add(()->own(a));
        if(!site.isEmpty()){rows.add(allowed?"Block ads on "+site:"Allow ads on "+site);acts.add(()->{
            Set<String> next=new HashSet<>(open);
            if(allowed)next.removeIf(h->site.equals(h)||site.endsWith("."+h));else next.add(site);
            open=next;saved.edit().putStringSet("open",next).apply();
            applied(a,allowed?"Blocking ads on "+site:"Allowing ads on "+site);
        });}
        rows.add("Check for list updates");acts.add(()->{
            a.shield.setText("Updating…");
            update((changed,failed)->{
                if(a.gone())return;
                paint(a);a.message(!failed.isEmpty()?"Could not update "+failed:changed>0?"Lists updated":"Already up to date");
                if(changed>0&&a.active&&Address.web(a.url))a.engine.reload();
            });
        });
        rows.add(on?"Disable blocking":"Enable blocking");acts.add(()->{
            on=!on;saved.edit().putBoolean("on",on).apply();applied(a,on?"Blocking is on":"Blocking is off");
        });
        rows.add("Close");acts.add(()->{});
        Popup.grid(a,"Ad blocker",rows.toArray(new String[0]),-1,null,(d,i)->acts.get(i).run(),null);
    }
    /** Asked once. The app works without them. */
    void ask(BrowserActivity a,Runnable then){
        if(saved.getBoolean("asked",false)){then.run();return;}
        saved.edit().putBoolean("asked",true).apply();
        Popup.inputs(new AlertDialog.Builder(a).setTitle("Add uBlock Origin’s filters?")
            .setMessage("Ads and trackers are already blocked with EasyList and EasyPrivacy. uBlock Origin’s own filters block more, such as video ads. Cove would download them from the uBlock Origin project (about 3 MB) and keep them updated. You can change this under Ad blocker, Filter lists.")
            .setNegativeButton("Not now",null).setPositiveButton("Add",(d,i)->{
                SharedPreferences.Editor e=saved.edit();
                for(Source l:SOURCES)if(l.trusted)e.putBoolean("list."+l.id,true);
                e.apply();fetch(a);
            }).setOnDismissListener(d->then.run()).show());
    }
    private void fetch(BrowserActivity a){
        a.shield.setText("Updating…");
        update((changed,failed)->{
            if(a.gone())return;
            if(!failed.isEmpty()&&changed==0){paint(a);a.message("Could not update "+failed);}
            else applied(a,!failed.isEmpty()?"Could not update "+failed:"Filter lists added");
        });
    }
    private void lists(BrowserActivity a){
        String[] names=new String[SOURCES.length];boolean[] now=new boolean[names.length];
        for(int i=0;i<names.length;i++){names[i]=SOURCES[i].name+"  ·  "+SOURCES[i].note;now[i]=uses(SOURCES[i]);}
        boolean[] before=now.clone();
        Popup.inputs(new AlertDialog.Builder(a).setTitle("Filter lists").setMultiChoiceItems(names,now,(d,i,yes)->now[i]=yes)
            .setNegativeButton("Cancel",null).setPositiveButton("Save",(d,x)->{
                if(Arrays.equals(before,now))return;
                SharedPreferences.Editor e=saved.edit();boolean missing=false;
                for(int i=0;i<now.length;i++){
                    e.putBoolean("list."+SOURCES[i].id,now[i]);
                    missing|=now[i]&&!before[i]&&!new File(dir,SOURCES[i].id+".txt").isFile();
                }
                e.apply();
                if(missing)fetch(a);else rebuild(a,"Filter lists saved");
            }).show());
    }
    private void own(BrowserActivity a){
        EditText text=new EditText(a);
        text.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_MULTI_LINE|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        text.setMinLines(3);text.setMaxLines(7);text.setHint("One filter on each line, such as ||example.com^");
        text.setText(saved.getString("own",""));
        AlertDialog box=Popup.inputs(new AlertDialog.Builder(a).setTitle("My filters").setView(text)
            .setNegativeButton("Cancel",null).setPositiveButton("Save",(d,i)->{
                String next=text.getText().toString().trim();
                if(next.equals(saved.getString("own","")))return;
                saved.edit().putString("own",next).apply();rebuild(a,"My filters saved");
            }).show());
        text.setOnClickListener(v->a.showKeyboard(text));
        text.requestFocus();
    }
}
