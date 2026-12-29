package tv.cove.home;

import tv.cove.input.Popup;
import android.app.*;
import android.os.Bundle;
import android.content.pm.PackageManager;
import android.content.SharedPreferences;
import android.widget.Toast;
import org.json.*;

public final class SourceActivity extends Activity {
    private SharedPreferences preferences;
    private String url,profile;
    private AlertDialog dialog;
    private JSONArray titles() throws JSONException {
        return new JSONArray(preferences.getString("titles","[]"));
    }
    @Override protected void onCreate(Bundle state){
        super.onCreate(state);
        url=getIntent().getStringExtra("url");
        if(!BrowserPackage.ID.equals(getCallingPackage())||
            getPackageManager().checkSignatures(getPackageName(),BrowserPackage.ID)!=PackageManager.SIGNATURE_MATCH||
            !PinActivity.valid(url)){finish();return;}
        preferences=getSharedPreferences("my-list",0);
        profile=preferences.getString("profileActive","main");
        try{
            JSONArray list=titles();
            String target=getIntent().getStringExtra("titleId");
            if(target!=null){
                for(int i=0;i<list.length();i++){
                    JSONObject t=list.getJSONObject(i);
                    if(target.equals(t.getString("id"))){confirm(t,false);return;}
                }
                missing();return;
            }
            if(list.length()==0){missing();return;}
            choose(list);
        }catch(Exception e){missing();}
    }
    void missing(){
        Toast.makeText(this,"Add a title in Cove TV → My List first.",Toast.LENGTH_LONG).show();finish();
    }
    void choose(JSONArray list)throws JSONException{
        String[] names=new String[list.length()];
        for(int i=0;i<names.length;i++){
            JSONObject t=list.getJSONObject(i);
            names[i]=t.getString("name")+"   ·   "+("series".equals(t.optString("type"))?"TV":"Movie")+"   "+t.optString("year");
        }
        dialog=Popup.inputs(new AlertDialog.Builder(this).setTitle("My List  ·  Choose a title")
            .setItems(names,(d,i)->confirm(list.optJSONObject(i),true))
            .setNegativeButton("Cancel",(d,i)->finish()).setOnCancelListener(d->finish()).show());
    }
    void back(boolean picker){
        if(!picker){finish();return;}
        try{choose(titles());}catch(Exception e){missing();}
    }
    void confirm(JSONObject title,boolean picker){
        if(title==null){missing();return;}
        String old=title.optString("url"),id=title.optString("id");
        String action=old.isEmpty()?"Set source":"Replace source";
        dialog=Popup.inputs(new AlertDialog.Builder(this).setTitle(action+" for "+title.optString("name")+"?")
            .setMessage(url+"\n\nOnly save a link you trust. Avoid private sign-in links.")
            .setNegativeButton(picker?"Back":"Cancel",(d,i)->back(picker))
            .setOnCancelListener(d->back(picker))
            .setPositiveButton(action,(d,index)->{
                try{
                    if(!profile.equals(preferences.getString("profileActive","main"))){missing();return;}
                    JSONArray current=titles();
                    for(int i=0;i<current.length();i++){
                        JSONObject t=current.getJSONObject(i);
                        if(!id.equals(t.getString("id")))continue;
                        if(t.has("preferred")||!url.equals(t.optString("url"))){
                            t.remove("matches");t.remove("detected");t.remove("app");
                            t.put("sourceChanged",System.currentTimeMillis());
                        }
                        t.remove("preferred");t.put("url",url).put("updated",System.currentTimeMillis());
                        preferences.edit().putLong("sourceRevision",preferences.getLong("sourceRevision",0)+1).putString("titles",current.toString()).apply();
                        setResult(RESULT_OK);finish();return;
                    }
                }catch(Exception ignored){}
                missing();
            }).show());
        android.view.View safe=dialog.getButton(AlertDialog.BUTTON_NEGATIVE);
        if(!safe.requestFocus())safe.post(safe::requestFocus);
    }
    @Override protected void onDestroy(){if(dialog!=null)dialog.dismiss();super.onDestroy();}
}
