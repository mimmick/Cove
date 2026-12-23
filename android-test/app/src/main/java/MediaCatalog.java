package tv.cove.home;

import java.io.*;
import java.net.*;
import org.json.*;

final class MediaCatalog {
    static boolean valid(String id){return id!=null && id.matches("tt[0-9]{5,12}");}
    static byte[] read(InputStream stream,int limit)throws IOException {
        try(InputStream in=stream;ByteArrayOutputStream out=new ByteArrayOutputStream()){
            byte[] block=new byte[16384];int n;
            while((n=in.read(block))!=-1){
                if(out.size()+n>limit)throw new IOException("Response too large");
                out.write(block,0,n);
            }
            return out.toByteArray();
        }
    }
    static byte[] fetch(String address,int limit)throws IOException{
        HttpURLConnection c=(HttpURLConnection)new URL(address).openConnection();
        c.setConnectTimeout(6500);c.setReadTimeout(9500);
        c.setRequestProperty("User-Agent","CoveTV/0.9");
        try{return read(c.getInputStream(),limit);}finally{c.disconnect();}
    }
    static String field(JSONObject m,String key,int limit){
        String s=m.isNull(key)?"":m.optString(key);
        return s.substring(0,Math.min(s.length(),limit));
    }
    static JSONObject summary(JSONObject m,String type)throws Exception{
        String id=m.optString("imdb_id",m.optString("id"));
        if(!valid(id)||!type.equals(m.optString("type"))||field(m,"name",160).isEmpty())throw new IOException();
        return new JSONObject().put("id",id).put("type",type).put("name",field(m,"name",160))
            .put("year",field(m,"releaseInfo",20));
    }
    static String parse(String type,String id,String response)throws Exception{
        JSONObject data=new JSONObject(response);
        if(id.isEmpty()){
            JSONArray source=data.getJSONArray("metas"),out=new JSONArray();
            for(int i=0;i<source.length()&&out.length()<25;i++){
                try{out.put(summary(source.getJSONObject(i),type));}catch(Exception invalid){}
            }
            return out.toString();
        }
        JSONObject m=data.getJSONObject("meta"),out=summary(m,type);
        if(!id.equals(out.getString("id")))throw new IOException();
        out.put("date",field(m,"released",10)).put("description",field(m,"description",1200))
            .put("status",field(m,"status",35)).put("runtime",field(m,"runtime",30));
        JSONObject episodeNames=new JSONObject(),synopses=new JSONObject();
        int budget=120000;
        JSONArray videos=m.optJSONArray("videos");
        JSONObject seasons=new JSONObject(),minutes=new JSONObject();
        java.util.Set<Long> episodes=new java.util.HashSet<>();
        if(videos!=null)for(int n=0;n<videos.length();n++){
            JSONObject v=videos.optJSONObject(n);if(v==null)continue;
            int season=v.optInt("season",-1),episode=v.optInt("episode",v.optInt("number",-1));
            if(season<1||episode<1||episode>99999)continue;
            String label=field(v,"title",150).trim();
            if(label.isEmpty())label=field(v,"name",150).trim();
            if(!label.isEmpty()&&episodeNames.length()<2500)episodeNames.put(season+"x"+episode,label);
            String synopsis=field(v,"overview",480).trim();
            if(synopsis.isEmpty())synopsis=field(v,"description",480).trim();
            if(!synopsis.isEmpty()&&budget>=synopsis.length()){
                synopses.put(season+"x"+episode,synopsis);budget-=synopsis.length();
            }
            int runtime=v.optInt("runtime",0);
            if(runtime==0)runtime=v.optInt("runtimeMinutes",0);
            if(runtime>0&&runtime<=360&&minutes.length()<2500)minutes.put(season+"x"+episode,runtime);
            episodes.add(season*100000L+episode);
            String key=String.valueOf(season);
            seasons.put(key,Math.max(episode,seasons.optInt(key)));
        }
        if(!episodes.isEmpty())out.put("episodeCount",episodes.size());
        return out.put("synopses",synopses).put("episodeNames",episodeNames).put("seasons",seasons).put("minutes",minutes).toString();
    }
    static String request(String type,String id,String query)throws Exception{
        if(!("movie".equals(type)||"series".equals(type)))throw new IOException();
        String path;
        if(id.isEmpty()&&!query.isEmpty()&&query.length()<=100)
            path="catalog/"+type+"/top/search="+URLEncoder.encode(query,"UTF-8").replace("+","%20");
        else if(valid(id))path="meta/"+type+"/"+id;
        else throw new IOException();
        byte[] response=fetch("https://v3-cinemeta.strem.io/"+path+".json",id.isEmpty()?300000:3500000);
        // A long series is several megabytes. Rust reads it without a Java object tree.
        String details=id.isEmpty()?null:NativeData.parseTitle(type,id,response);
        return details!=null?details:parse(type,id,new String(response,"UTF-8"));
    }
}
