package tv.cove.browser;

import java.util.*;
import org.json.*;

// Decides once per video whether the page still shows the My List episode that opened it.
// It runs a few seconds after playback starts or a title changes. Nothing polls the page.
final class EpisodeCheck {
    private static final long SETTLE=5000,REPLY=1200;
    private final BrowserActivity a;
    private final Runnable look=this::look,judge=this::judge;
    private final List<String> clues=new ArrayList<>(24);
    private String settled="";
    private boolean waiting,asked;
    boolean enabled,ignored,quiet;
    private String readCode="";
    private EpisodeReason read;
    /** Set when the person says something else is playing: its kind, id and name for My List. */
    String kind="",id="",name="";
    EpisodeCheck(BrowserActivity owner){a=owner;}
    void start(){
        enabled=a.visit!=null&&a.strip.s>0&&a.strip.n>0&&a.getIntent().hasExtra("coveNames");
    }
    void close(){a.toolbar.removeCallbacks(look);a.toolbar.removeCallbacks(judge);waiting=false;clues.clear();}
    private EpisodeGuide guide(){
        return new EpisodeGuide(a.getIntent().getStringExtra("coveNames"),a.shortcutName,a.getIntent().getStringExtra("coveOriginal"));
    }
    ShelfList shelf(){return new ShelfList(a.getIntent().getStringExtra("coveShelf"));}
    boolean placed(){return a.getIntent().getBooleanExtra("covePlaced",false);}
    private String[] live(){return new String[]{a.viewing.media,a.viewing.file,a.viewing.page,a.viewing.album};}
    /** The episode the current titles name, for the next-episode prompt. */
    String code(){
        String[] texts=live();
        if(shelf().named(a.shortcutName,texts)>=0)return "";
        EpisodeGuide g=guide();
        int r=g.check(texts,a.strip.s,a.strip.n);
        if(r==EpisodeGuide.OTHER){readCode="S"+g.season+" E"+g.episode;read=EpisodeReason.found(g);return readCode;}
        return r==EpisodeGuide.SAME?"S"+a.strip.s+" E"+a.strip.n:"";
    }
    /** What on the page named this episode. */
    EpisodeReason why(String code){return read!=null&&code.equals(readCode)?read:EpisodeReason.titled(code);}
    String title(int s,int n){return guide().name(s,n);}
    private String key(){return a.viewing.media+"|"+a.viewing.page+"|"+a.url;}
    void settle(){settled=key();close();}
    /** Playback started or a title changed. Wait for the page to settle, then look once. */
    void changed(){
        if(!enabled||ignored||settled.equals(key()))return;
        close();a.toolbar.postDelayed(look,SETTLE);
    }
    private void look(){
        if(!enabled||ignored||!a.canAsk()||settled.equals(key()))return;
        ShelfList shelf=shelf();
        int other=shelf.named(a.shortcutName,live());
        if(other>=0){settle();a.prompt.still(other,EpisodeReason.other("mfpl".charAt(shelf.from)));return;}
        EpisodeGuide g=guide();
        int r=g.check(live(),a.strip.s,a.strip.n);
        if(r==EpisodeGuide.SAME){settle();return;}
        if(r==EpisodeGuide.OTHER){settle();a.prompt.match(g.season,g.episode,g.title,EpisodeReason.found(g));return;}
        clues.clear();waiting=true;
        boolean page=a.menu.clues(),frame=a.videos.command("clues");
        a.toolbar.postDelayed(judge,page||frame?REPLY:0);
    }
    void heard(JSONArray list,boolean frame){
        if(!waiting||list==null)return;
        for(int i=0;i<list.length()&&clues.size()<48;i++){
            String s=list.optString(i);
            if(s.length()>2&&s.length()<=161&&(s.charAt(0)=='A'||s.charAt(0)>='a'&&s.charAt(0)<='c')&&!clues.contains(s))clues.add(s);
        }
    }
    private void judge(){
        if(!waiting)return;
        waiting=false;
        if(!a.canAsk()){clues.clear();return;}
        EpisodeGuide g=guide();
        int r=g.judge(live(),clues,a.strip.s,a.strip.n);
        settle();
        if(r==EpisodeGuide.SAME)return;
        if(r==EpisodeGuide.OTHER)a.prompt.match(g.season,g.episode,g.title,EpisodeReason.found(g));
        else if(r==EpisodeGuide.TITLE||known()){if(!placed())a.prompt.pick(EpisodeReason.unplaced(r!=EpisodeGuide.TITLE));}
        else if(!asked){asked=true;a.prompt.still(-1,EpisodeReason.unnamed());}
    }
    // A page that never names the show is confirmed once, then recognised by its title and address.
    private String mark(){
        String path=a.url.replaceFirst("[?#].*","").replaceFirst("(?i)(?:/(?:season|episode|s|e)?[-_]?\\d{1,4}){1,2}/?$","");
        return Integer.toHexString((a.shortcutName+"|"+a.shortcut+"|"+a.viewing.page+"|"+path).hashCode());
    }
    private boolean known(){return (" "+a.getPreferences(0).getString("knownPages","")+" ").contains(" "+mark()+" ");}
    void remember(){
        if(known())return;
        String all=(a.getPreferences(0).getString("knownPages","")+" "+mark()).trim();
        // Sixty-four short marks at most.
        while(all.length()>64*9)all=all.substring(all.indexOf(' ')+1);
        a.getPreferences(0).edit().putString("knownPages",all).apply();
    }
    void place(){a.getIntent().putExtra("covePlaced",true);}
    /** The person chose something other than the title that opened this page. */
    void replace(String what,String title,String label){
        kind=what;id=title;name=label;enabled=false;settle();
    }
    String answer(){
        if(kind.isEmpty())return null;
        try{return new JSONObject().put("kind",kind).put("id",id).put("name",name).put("s",a.strip.s).put("n",a.strip.n).toString();}
        catch(JSONException e){return null;}
    }
}
