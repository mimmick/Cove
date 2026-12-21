package tv.cove.home;

import android.content.*;
import android.media.MediaMetadata;
import android.media.session.*;
import android.service.notification.NotificationListenerService;
import java.util.*;
import org.json.*;

// Only active media controllers are observed. No notification contents are read.
public final class WatchSessions extends NotificationListenerService {
    private MediaSessionManager manager;
    private final Map<MediaSession.Token,Observer> tracked=new HashMap<>();
    private final MediaSessionManager.OnActiveSessionsChangedListener changes=this::sessions;
    private SharedPreferences prefs;
    private final SharedPreferences.OnSharedPreferenceChangeListener toggle=(p,key)->{
        if("enabled".equals(key))sync();
    };
    static volatile boolean connected;
    @Override public void onListenerConnected(){
        cleanup();
        connected=true;
        prefs=getSharedPreferences("watchApps",0);
        prefs.registerOnSharedPreferenceChangeListener(toggle);
        sync();
    }
    void sync(){
        stopWatching();
        if(prefs==null||!prefs.getBoolean("enabled",false))return;
        manager=(MediaSessionManager)getSystemService(MEDIA_SESSION_SERVICE);
        ComponentName name=new ComponentName(this,WatchSessions.class);
        try{
            manager.addOnActiveSessionsChangedListener(changes,name);
            sessions(manager.getActiveSessions(name));
        }catch(SecurityException ignored){stopWatching();}
    }
    private void sessions(List<MediaController> list){
        if(manager==null)return;
        Set<MediaSession.Token> active=new HashSet<>();
        if(list!=null)for(MediaController c:list){
            if(!PlaybackInfo.supported(c.getPackageName()))continue;
            MediaSession.Token token=c.getSessionToken();active.add(token);
            if(!tracked.containsKey(token)){
                Observer o=new Observer(c);tracked.put(token,o);c.registerCallback(o);o.check();
            }
        }
        for(MediaSession.Token t:new ArrayList<>(tracked.keySet()))if(!active.contains(t))tracked.remove(t).release();
    }
    private class Observer extends MediaController.Callback {
        final MediaController controller;
        String last="";
        Observer(MediaController c){controller=c;}
        void release(){controller.unregisterCallback(this);}
        @Override public void onMetadataChanged(MediaMetadata m){check();}
        @Override public void onPlaybackStateChanged(PlaybackState s){check();}
        boolean playing;
        void check(){
            if(prefs==null||!prefs.getBoolean("enabled",false)||!tracked.containsValue(this))return;
            PlaybackState state=controller.getPlaybackState();
            if(state==null)return;
            boolean active=state.getState()==PlaybackState.STATE_PLAYING;
            if(!active&&!playing)return;
            MediaMetadata m=controller.getMetadata();if(m==null)return;
            PlaybackInfo info=PlaybackInfo.parse(m.getString(MediaMetadata.METADATA_KEY_DISPLAY_TITLE),
                m.getString(MediaMetadata.METADATA_KEY_TITLE),m.getString(MediaMetadata.METADATA_KEY_ALBUM),
                m.getString(MediaMetadata.METADATA_KEY_DISPLAY_SUBTITLE),m.getString(MediaMetadata.METADATA_KEY_DISPLAY_DESCRIPTION));
            if(info.name.isEmpty())return;
            String key=info.name+"|"+info.season+"|"+info.episode+"|"+info.episodeName;
            boolean complete=PlaybackInfo.finished(state.getPosition(),m.getLong(MediaMetadata.METADATA_KEY_DURATION));
            if(!active&&(!complete||!last.equals(key))){
                if(state.getState()==PlaybackState.STATE_STOPPED){last="";playing=false;}
                return;
            }
            playing=active;
            if(complete)key+="|done";
            if(last.equals(key))return;
            last=key;
            try{
                JSONArray entries=new JSONArray(prefs.getString("recent","[]"));
                String app=controller.getPackageName();
                long now=System.currentTimeMillis();
                for(int i=entries.length()-1;i>=0;i--){
                    JSONObject old=entries.getJSONObject(i);
                    if(now-old.optLong("time")>7L*86400000)entries.remove(i);
                    else if(app.equals(old.optString("app"))&&info.name.equalsIgnoreCase(old.optString("name"))){
                        if(info.episode==0&&old.optInt("episode")>0&&now-old.optLong("time")<30000)return;
                        entries.remove(i);
                    }
                }
                while(entries.length()>=24)entries.remove(0);
                long stamp=Math.max(now,prefs.getLong("stamp",0)+1);
                entries.put(new JSONObject().put("name",info.name).put("episodeName",info.episodeName).put("app",app).put("time",stamp)
                    .put("season",info.season).put("episode",info.episode).put("complete",complete));
                prefs.edit().putLong("stamp",stamp).putString("recent",entries.toString()).apply();
            }catch(JSONException ignored){}
        }
    }
    void stopWatching(){
        if(manager!=null)manager.removeOnActiveSessionsChangedListener(changes);
        manager=null;for(Observer o:tracked.values())o.release();tracked.clear();
    }
    void cleanup(){
        connected=false;
        stopWatching();
        if(prefs!=null)prefs.unregisterOnSharedPreferenceChangeListener(toggle);
        prefs=null;
    }
    @Override public void onListenerDisconnected(){cleanup();}
    @Override public void onDestroy(){cleanup();super.onDestroy();}
}
