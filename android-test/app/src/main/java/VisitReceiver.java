package tv.cove.home;

import android.content.*;

public final class VisitReceiver extends BroadcastReceiver {
    @Override public void onReceive(Context context,Intent intent){
        if("tv.cove.PLAYBACK".equals(intent.getAction())){
            SharedPreferences w=context.getSharedPreferences("watchApps",0);
            if(!w.getBoolean("webDetect",true))return;
            try{
                long stamp=Math.max(System.currentTimeMillis(),Math.max(w.getLong("webStamp",0),w.getLong("stamp",0))+1);
                org.json.JSONObject e=new org.json.JSONObject().put("time",stamp).put("browser",true)
                    .put("complete",intent.getBooleanExtra("finished",false));
                for(String k:new String[]{"media","album","page","file"}){
                    String s=intent.getStringExtra(k);
                    if(s!=null&&s.length()<=250&&!s.contains("://"))e.put(k,s);
                }
                w.edit().putString("webEvent",e.toString()).putLong("webStamp",stamp).apply();
            }catch(org.json.JSONException ignored){}
            return;
        }
        if(!"tv.cove.VISIT".equals(intent.getAction()))return;
        SharedPreferences p=context.getSharedPreferences("watchApps",0);
        String token=p.getString("visit",null);
        if(token==null||!token.equals(intent.getStringExtra("visit")))return;
        int ms=intent.getIntExtra("manualS",0),mn=intent.getIntExtra("manualE",0);
        boolean manual=ms>0&&ms<=999&&mn>0&&mn<=9999;
        String answer=intent.getStringExtra("answer");
        if(answer!=null&&answer.length()>1000)answer=null;
        boolean going=intent.getBooleanExtra("going",false);
        if(going){try{if(!manual||!new org.json.JSONObject(p.getString("snapshot","{}" )).has("id"))return;}catch(Exception ignored){return;}}
        boolean told=manual||answer!=null;
        long elapsed=Math.max(told?1:0,intent.getLongExtra("elapsed",0));
        if(elapsed<=0||elapsed>86400000L||!told&&elapsed<=p.getLong("elapsed",0))return;
        p.edit().putBoolean("going",going).putString("answer",answer).putInt("manualS",manual?ms:0).putInt("manualE",manual?mn:0).putInt("steps",Math.min(100,Math.max(0,intent.getIntExtra("confirmedSteps",0))))
            .putBoolean("declined",intent.getBooleanExtra("declined",false)).putBoolean("timedPlayback",intent.getBooleanExtra("timedPlayback",false)).putLong("elapsed",elapsed).putLong("returned",System.currentTimeMillis()).apply();
    }
}
