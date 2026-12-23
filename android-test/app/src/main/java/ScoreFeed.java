package tv.cove.home;
import java.util.*;
import java.io.*;
import java.net.*;
import java.util.zip.GZIPInputStream;
import java.text.SimpleDateFormat;

final class ScoreFeed {
    private static final String METACRITIC="https://www.metacritic.com/news/";
    private static final Map<String,String> CHANNELS=new HashMap<>();
    static{
        String[] ids={"netflix","UCWOA1ZGywLbqmigxE4Qlvuw",
            "sony","UCz97F7dMxBNOfGYu3rx8aCw",
            "prime","UCQJWtTnAHhEG5w4uN0udnUQ",
            "universal","UCq0OueAsdxH6b8nyAspwViw",
            "paramount","UCF9imwPMSGz4Vq1NiTWCC7g",
            "disney","UC_5niPa-d35gg88HaS7RrIw",
            "warner","UCjmJDM5pRKbUlVIzDYYWb6g",
            "marvel","UCvC4D8onUfXzvjTOM-dBfEA",
            "a24","UCuPivVjnfNo4mb3Oog_frZg",
            "hbomax","UCx-KWLTKlB83hDI6UKECtJQ",
            "appletv","UC1Myj674wRVXB9I4c6Hm5zA",
            "neon","UCpy5dRhZd-JbZP4NsrnLt1w",
            "focus","UCU4SM3j_9TNWaSu8KdGV50g"};
        for(int i=0;i<ids.length;i+=2)CHANNELS.put(ids[i],ids[i+1]);
    }
    static String date(long when){
        SimpleDateFormat f=new SimpleDateFormat("yyyyMMdd",Locale.US);
        f.setTimeZone(TimeZone.getTimeZone("America/New_York"));return f.format(new Date(when));
    }
    static String endpoint(String key,long now){
        String base="https://site.api.espn.com/apis/site/v2/sports/";
        String[] p=key.split(":",-1);
        if(p.length!=2)return null;
        String league=p[0],arg=p[1];
        if(league.equals("verify")){
            // The free public key. It returns one event for a name and UTC date.
            if(!arg.matches("([0-9]{4}-[0-9]{2}-[0-9]{2}|any)/[A-Za-z0-9_.'-]{3,90}"))return null;
            int cut=arg.indexOf('/');String day=arg.substring(0,cut);
            return "https://www.thesportsdb.com/api/v1/json/123/searchevents.php?e="+arg.substring(cut+1).replace("'","%27")+(day.equals("any")?"":"&d="+day);
        }
        if(league.equals("film")){
            String tomatoes="https://www.rottentomatoes.com/browse/movies_",tv="https://api.tvmaze.com/schedule";
            if(arg.equals("soon"))return tomatoes+"coming_soon/sort:popular";
            if(arg.equals("theaters"))return tomatoes+"in_theaters/sort:popular";
            if(arg.equals("home"))return tomatoes+"at_home/sort:popular";
            if(arg.equals("calendar"))return METACRITIC+"upcoming-movie-release-dates-schedule/";
            if(arg.equals("tvcal"))return METACRITIC+"tv-premiere-dates/";
            // Worldwide streaming, US streaming and US television, without every other country's shows.
            if(arg.matches("(us-|tv-)?[0-9]{4}-[0-9]{2}-[0-9]{2}")){
                String day=arg.substring(arg.length()-10);
                return arg.startsWith("tv-")?tv+"?country=US&date="+day:tv+"/web?date="+day+"&country="+(arg.startsWith("us-")?"US":"");
            }
            String channel=CHANNELS.get(arg);
            if(channel!=null)return "https://www.youtube.com/feeds/videos.xml?channel_id="+channel;
            return null;
        }
        if(league.matches("mma/(ufc|pfl)")){
            // The page adds a day count only when its timeframe is longer than the usual 45 days.
            if(!arg.matches("(events|[*])?([0-9]{2,3})?"))return null;
            String days=arg.replaceAll("[^0-9]","");
            return base+league+"/scoreboard?dates="+date(now-3*86400000L)+"-"+date(now+Math.max(46L,Math.min(181L,days.isEmpty()?0:Long.parseLong(days)+1))*86400000);
        }
        if(!league.matches("basketball/(nba|wnba|mens-college-basketball|womens-college-basketball)|football/(nfl|college-football)|hockey/nhl|baseball/mlb|soccer/[a-z0-9_][a-z0-9._-]{0,64}")||league.contains(".."))return null;
        if(arg.equals("teams"))return base+league+"/teams?limit=1000";
        if(arg.matches("day[0-9]{8}"))return base+league+"/scoreboard?dates="+arg.substring(3)+(league.contains("college")?"&limit=300":"");
        if(arg.equals("events"))return base+league+"/scoreboard";
        if(arg.matches("game[0-9]{1,12}"))return base+league+"/scoreboard/"+arg.substring(4);
        if(arg.matches("[0-9]{1,12}"))return base+league+"/teams/"+arg+"/schedule"+(league.startsWith("soccer/")?"?fixture=true":"");
        return null;
    }
    volatile HttpURLConnection active;
    void stop(){HttpURLConnection c=active;if(c!=null)c.disconnect();}
    String fetch(String key)throws Exception{
        String url=endpoint(key,System.currentTimeMillis());
        if(url==null)throw new IOException();
        byte[] response=bytes(url,5*1024*1024);
        // Drop unused fields here so the page parses kilobytes on its UI thread, not megabytes.
        boolean json=!key.startsWith("film:")||url.startsWith("https://api.tvmaze.com/");
        String small=json?NativeData.slimFeed(response):null;
        if(small!=null)return small;
        String text=new String(response,"UTF-8");
        return url.startsWith(METACRITIC)?calendar(text):text;
    }
    /** Keeps the calendar tables, which are a fifth of the page, and drops the attributes the page never reads. */
    static String calendar(String page){
        int start=page.indexOf("<h3 class=\"cms-h3\">"),end=page.lastIndexOf("</table>");
        if(start<0||end<start)return "";
        return page.substring(start,end+8).replaceAll("<(table|tr|td|div|span|strong|em|p)\\s[^>]*>","<$1>").replaceAll("<a class=\"o-inline-score[^>]*>","<a>");
    }
    byte[] bytes(String url,int limit)throws Exception{
        HttpURLConnection c=(HttpURLConnection)new URL(url).openConnection();
        active=c;
        try{
            c.setConnectTimeout(6500);c.setReadTimeout(9500);c.setInstanceFollowRedirects(false);
            c.setRequestProperty("User-Agent","CoveTV/0.7 (https://github.com/mimmick/Cove)");
            c.setRequestProperty("Accept-Encoding","gzip");
            if(c.getResponseCode()!=200)throw new IOException();
            try(InputStream in="gzip".equalsIgnoreCase(c.getContentEncoding())?new GZIPInputStream(c.getInputStream()):c.getInputStream()){
                ByteArrayOutputStream out=new ByteArrayOutputStream();
                byte[] buf=new byte[16384];int n;
                while((n=in.read(buf))!=-1){
                    if(Thread.currentThread().isInterrupted()||out.size()+n>limit)throw new IOException();
                    out.write(buf,0,n);
                }
                return out.toByteArray();
            }
        }finally{active=null;c.disconnect();}
    }
}
