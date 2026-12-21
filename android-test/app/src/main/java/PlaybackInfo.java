package tv.cove.home;

import java.util.regex.*;
import java.util.*;

final class PlaybackInfo {
    private static final Set<String> SUPPORTED=new HashSet<>(Arrays.asList(
        "com.disney.disneyplus","com.crunchyroll.crunchyroid","com.crunchyroll.crunchyroid.tv",
        "com.crunchyroll.android.tv","com.netflix.ninja","com.netflix.mediaclient",
        "com.cbs.ott","com.cbs.app","com.hulu.livingroomplus","com.hulu.plus",
        "com.amazon.amazonvideo.livingroom","com.amazon.avod.thirdpartyclient"));
    static boolean supported(String pkg){return SUPPORTED.contains(pkg);}
    private static final Pattern EP=Pattern.compile("(?i)\\b(?:s(?:eason)?\\s*(\\d{1,3})[\\s,:|–-]*)?e(?:p(?:isode)?)?\\.?\\s*#?(\\d{1,5})\\b|\\b(\\d{1,3})x(\\d{1,5})\\b");
    private static final Pattern SEASON=Pattern.compile("(?i)\\bseason\\s*(\\d{1,3})\\b");
    String name="",episodeName="";
    int season,episode;
    static PlaybackInfo parse(String... fields){
        PlaybackInfo result=new PlaybackInfo();
        String prefix="";int index=0;
        for(String raw:fields){
            int fieldIndex=index++;if(raw==null)continue;
            String field=raw.trim().replace('_',' ').replace('.',' ');
            Matcher s=SEASON.matcher(field);
            if(s.find())result.season=Integer.parseInt(s.group(1));
            Matcher e=EP.matcher(field);
            if(e.find()){
                String n=e.group(1)!=null?e.group(1):e.group(3);
                if(n!=null)result.season=Integer.parseInt(n);
                result.episode=Integer.parseInt(e.group(2)!=null?e.group(2):e.group(4));
                String tail=field.substring(e.end()).replaceFirst("^[\\s:|,·–—-]+","").trim();
                if(fieldIndex<4&&tail.length()>0&&tail.length()<=150)result.episodeName=tail;
                field=field.substring(0,e.start());
            }
            field=SEASON.matcher(field).replaceFirst("").replaceFirst("[\\s:|,·–—-]+$","").trim();
            if(field.length()<2||field.length()>100||field.matches("(?i)(Disney\\+|Crunchyroll|Netflix|Hulu|Paramount\\+|Prime Video|Amazon Prime Video|Advertisement|Ad break|Playing|Episode|Season)"))continue;
            if(fieldIndex==4&&prefix.isEmpty()&&!e.reset().find())continue;
            if(fieldIndex==2&&!result.name.isEmpty()&&!field.equalsIgnoreCase(result.name)&&result.episodeName.isEmpty())result.episodeName=result.name;
            if(fieldIndex==3&&!field.equalsIgnoreCase(result.name)&&result.episodeName.isEmpty())result.episodeName=field;
            if(result.name.isEmpty()||fieldIndex==2)result.name=field;
            if(e.reset().find()&&prefix.isEmpty())prefix=field;
        }
        if(!prefix.isEmpty())result.name=prefix;
        if(result.name.isEmpty())result.name=result.episodeName;
        if(result.name.isEmpty()&&result.episode>0)result.name="Episode "+result.episode;
        return result;
    }
    static boolean finished(long pos,long duration){
        return duration>=60000&&pos>=duration*.95&&pos<=duration+5000;
    }
}
