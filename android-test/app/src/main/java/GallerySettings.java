package tv.cove.home;

import tv.cove.input.Popup;
import android.app.*;
import android.content.*;
import android.database.Cursor;
import android.provider.MediaStore;
import android.widget.*;
import java.io.*;
import java.net.*;
import java.util.*;
import org.json.*;

final class GallerySettings {
    private final MainActivity a;
    private final SharedPreferences p;
    GallerySettings(MainActivity activity){a=activity;p=Gallery.prefs(a);}
    private String on(String k,boolean def){return p.getBoolean(k,def)?"On":"Off";}
    private String[] times(int[] vals){
        String[] labels=new String[vals.length];
        for(int i=0;i<vals.length;i++){int t=vals[i];labels[i]=t==0?"Off":t<60?t+" seconds":(t/60)+" min";}
        return labels;
    }
    private void pick(String title,String[] values,String key,int def){
        Popup.inputs(new AlertDialog.Builder(a).setTitle(title).setSingleChoiceItems(values,p.getInt(key,def),(d,i)->{
            d.dismiss();
            if(key.equals("mode")&&i==5){albums();return;}
            if(key.equals("units")&&i>0&&!p.contains("city")){city(i);return;}
            p.edit().putInt(key,i).apply();show();
        }).setNegativeButton("Back",(d,i)->show()).show());
    }
    private void flip(String key,boolean def){p.edit().putBoolean(key,!p.getBoolean(key,def)).apply();show();}
    void show(){
        String[] items={"Start now","Photos  ·  "+Gallery.SOURCES[p.getInt("mode",0)],
            "Idle time in Cove  ·  "+times(Gallery.IDLE)[p.getInt("idle",3)],
            "Change picture every  ·  "+times(Gallery.SPEED)[p.getInt("speed",2)],
            "Clock  ·  "+Gallery.CLOCKS[p.getInt("clock",0)],"Show date  ·  "+on("date",true),
            "Weather  ·  "+Gallery.UNITS[p.getInt("units",1)],"Weather city  ·  "+p.getString("city","Choose city"),
            "Photo credits  ·  "+on("credit",true),"Fit entire image  ·  "+on("fit",false),
            "My photos  ·  "+p.getString("album","All albums"),
            "Show my filenames  ·  "+on("names",false),"Wi-Fi name  ·  "+on("ssid",false),"Controls and sources"};
        Popup.inputs(new AlertDialog.Builder(a).setTitle("Cove Gallery").setItems(items,(d,i)->{
            switch(i){
                case 0:a.startSaver();break;
                case 1:pick("Photo source",Gallery.SOURCES,"mode",0);break;
                case 2:pick("Idle time in Cove",times(Gallery.IDLE),"idle",3);break;
                case 3:pick("Slideshow speed",times(Gallery.SPEED),"speed",2);break;
                case 4:pick("Clock",Gallery.CLOCKS,"clock",0);break;
                case 5:flip("date",true);break;
                case 6:pick("Temperature",Gallery.UNITS,"units",1);break;
                case 7:city(Math.max(1,p.getInt("units",1)));break;
                case 8:flip("credit",true);break;
                case 9:flip("fit",false);break;
                case 10:albums();break;
                case 11:flip("names",false);break;
                case 12:
                    if(p.getBoolean("ssid",false)||a.checkSelfPermission("android.permission.ACCESS_FINE_LOCATION")==0)flip("ssid",false);
                    else Popup.inputs(new AlertDialog.Builder(a).setTitle("Show Wi-Fi name?")
                        .setMessage("Android requires precise location permission to reveal the network name. Cove reads the name locally and does not request GPS coordinates. If hidden, the gallery shows Wi-Fi and signal strength.")
                        .setPositiveButton("Continue",(box,n)->a.requestPermissions(new String[]{"android.permission.ACCESS_COARSE_LOCATION","android.permission.ACCESS_FINE_LOCATION"},72))
                        .setNegativeButton("Back",(box,n)->show()).show());
                    break;
                default:Popup.inputs(new AlertDialog.Builder(a).setTitle("Cove Gallery").setMessage("Only landscape photos appear. Left / Right, the wheel or a swipe changes the photo. Play / Pause, X, □, a right-click or a long press pauses. OK, Back, a click or a tap returns to Cove.\n\nOnline modes stream classic Chromecast images from Google-hosted links archived by Deirdre Connolly. Offline gallery includes Unsplash, NASA and The Met. Weather data by Open-Meteo (https://open-meteo.com), rounded and converted under CC BY 4.0 https://creativecommons.org/licenses/by/4.0/. My photos stays on your TV.").setPositiveButton("Back",(box,n)->show()).show());
            }
        }).setNegativeButton("Done",null).show());
    }
    private void tell(String m){Toast.makeText(a,m,Toast.LENGTH_LONG).show();}
    void albums(){
        if(a.checkSelfPermission(Gallery.permission())!=0){a.requestPermissions(new String[]{Gallery.permission()},71);return;}
        new Thread(()->{
            TreeSet<String> names=new TreeSet<>();
            try(Cursor cur=a.getContentResolver().query(MediaStore.Images.Media.EXTERNAL_CONTENT_URI,new String[]{"bucket_display_name"},null,null,null)){
                while(cur!=null&&cur.moveToNext())if(!cur.isNull(0))names.add(cur.getString(0));
            }catch(Exception ignored){}
            List<String> entries=new ArrayList<>(names);entries.add(0,"All albums");
            a.runOnUiThread(()->{
                if(a.isFinishing()||a.isDestroyed())return;
                Popup.inputs(new AlertDialog.Builder(a).setTitle("My photos on this device").setItems(entries.toArray(new String[0]),(d,i)->{
                    SharedPreferences.Editor e=p.edit().putInt("mode",5);
                    if(i==0)e.remove("album");else e.putString("album",entries.get(i));
                    e.apply();show();
                }).show());
            });
        }).start();
    }
    private void city(int units){
        EditText input=new EditText(a);input.setSingleLine();input.setHint("City or postal code");
        Popup.inputs(new AlertDialog.Builder(a).setTitle("Weather location").setMessage("Open-Meteo receives the search and selected city coordinates.").setView(input)
            .setNegativeButton("Cancel",null).setPositiveButton("Search",(d,i)->{
                String q=input.getText().toString().trim();if(q.isEmpty())return;
                tell("Searching…");
                new Thread(()->search(q,units)).start();
            }).show());
    }
    private void search(String q,int units){
        try{
            HttpURLConnection c=(HttpURLConnection)new URL("https://geocoding-api.open-meteo.com/v1/search?count=8&name="+URLEncoder.encode(q,"UTF-8")).openConnection();
            c.setConnectTimeout(7500);c.setReadTimeout(8000);
            StringBuilder body=new StringBuilder();
            try(BufferedReader r=new BufferedReader(new InputStreamReader(c.getInputStream(),"UTF-8"))){
                for(String s;(s=r.readLine())!=null;)body.append(s);
            }finally{c.disconnect();}
            JSONArray hits=new JSONObject(body.toString()).getJSONArray("results");
            String[] labels=new String[hits.length()];
            for(int j=0;j<labels.length;j++){
                JSONObject h=hits.getJSONObject(j);
                labels[j]=h.optString("name")+", "+h.optString("admin1")+" "+h.optString("country_code");
            }
            a.runOnUiThread(()->{
                if(a.isFinishing()||a.isDestroyed())return;
                Popup.inputs(new AlertDialog.Builder(a).setTitle("Choose a city").setItems(labels,(d,j)->{
                    JSONObject h=hits.optJSONObject(j);
                    p.edit().putString("city",h.optString("name")).putFloat("lat",(float)h.optDouble("latitude")).putFloat("lon",(float)h.optDouble("longitude")).putInt("units",units).apply();show();
                }).show());
            });
        }catch(Exception e){a.runOnUiThread(()->tell("No location found. Check the city or connection."));}
    }
}
