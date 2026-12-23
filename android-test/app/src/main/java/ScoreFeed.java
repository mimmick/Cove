package tv.cove.home;
import java.util.*;
import java.io.*;
import java.net.*;
import java.util.zip.GZIPInputStream;
import java.text.SimpleDateFormat;

final class ScoreFeed {
    static String date(long when){
        SimpleDateFormat f=new SimpleDateFormat("yyyyMMdd",Locale.US);
        f.setTimeZone(TimeZone.getTimeZone("America/New_York"));return f.format(new Date(when));
    }
    static String endpoint(String key,long now){
        String base="https://site.api.espn.com/apis/site/v2/sports/";
        String[] p=key.split(":",-1);
        if(p.length!=2)return null;
        String league=p[0],arg=p[1];
        if(league.equals("film")){
            if(arg.equals("movies"))return "https://www.rottentomatoes.com/browse/movies_coming_soon";
            if(arg.equals("recent"))return "https://www.rottentomatoes.com/browse/movies_at_home";
            if(arg.equals("premieres"))return "https://www.metacritic.com/news/tv-premiere-dates/";
            if(arg.matches("[0-9]{4}-[0-9]{2}-[0-9]{2}"))return "https://api.tvmaze.com/schedule/web?date="+arg;
            String feed="https://www.youtube.com/feeds/videos.xml?channel_id=";
            if(arg.equals("netflix"))return feed+"UCWOA1ZGywLbqmigxE4Qlvuw";
            if(arg.equals("sony"))return feed+"UCz97F7dMxBNOfGYu3rx8aCw";
            if(arg.equals("prime"))return feed+"UCQJWtTnAHhEG5w4uN0udnUQ";
            if(arg.equals("universal"))return feed+"UCq0OueAsdxH6b8nyAspwViw";
            return null;
        }
        if(league.matches("mma/(ufc|pfl)"))return base+league+"/scoreboard?dates="+date(now-86400000L)+"-"+date(now+46L*86400000);
        if(!league.matches("basketball/(nba|wnba|mens-college-basketball|womens-college-basketball)|football/(nfl|college-football)|hockey/nhl|baseball/mlb|soccer/[a-z0-9_][a-z0-9._-]{0,64}")||league.contains(".."))return null;
        if(arg.equals("teams"))return base+league+"/teams?limit=1000";
        if(arg.matches("day[0-9]{8}"))return base+league+"/scoreboard?dates="+arg.substring(3)+(league.contains("college")?"&limit=300":"");
        if(arg.equals("events"))return base+league+"/scoreboard";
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
        return small!=null?small:new String(response,"UTF-8");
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
