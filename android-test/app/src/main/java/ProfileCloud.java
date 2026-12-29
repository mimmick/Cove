package tv.cove.home;

import android.content.Context;
import android.content.SharedPreferences;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Base64;
import org.json.JSONObject;
import java.io.*;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.KeyStore;
import javax.crypto.*;
import javax.crypto.spec.GCMParameterSpec;
import javax.net.ssl.HttpsURLConnection;

/** Google refresh tokens stay on the Worker. Its encrypted bearer is stored
 * under an Android Keystore key, never returned to the launcher page. */
final class ProfileCloud {
    private static final String SYNC_HOST="the-lineup",SYNC_URL="https://cove-sync.the-lineup.workers.dev";
    private static final int MAX=3_000_000;
    private static final String ALIAS="cove.profile.session.v1";
    private final SharedPreferences prefs;
    static boolean validSlot(String slot){
        return "main".equals(slot)||(slot!=null&&slot.matches("[a-f0-9]{32}"));
    }
    ProfileCloud(Context context,String slot){
        if(!validSlot(slot))throw new IllegalArgumentException();
        // Preserve the original encrypted Home credential on upgrade.
        prefs=context.getSharedPreferences("main".equals(slot)?"profile-cloud":"profile-cloud-"+slot,0);
    }
    private SecretKey key() throws Exception {
        KeyStore ks=KeyStore.getInstance("AndroidKeyStore");ks.load(null);
        if(!ks.containsAlias(ALIAS)){
            KeyGenerator gen=KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES,"AndroidKeyStore");
            gen.init(new KeyGenParameterSpec.Builder(ALIAS,KeyProperties.PURPOSE_ENCRYPT|KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).build());
            gen.generateKey();
        }
        return (SecretKey)ks.getKey(ALIAS,null);
    }
    private String session(String host) throws Exception {
        if(!host.equals(prefs.getString("host","")))throw new IOException();
        Cipher cipher=Cipher.getInstance("AES/GCM/NoPadding");
        cipher.init(Cipher.DECRYPT_MODE,key(),new GCMParameterSpec(128,Base64.decode(prefs.getString("iv",""),Base64.NO_WRAP)));
        return new String(cipher.doFinal(Base64.decode(prefs.getString("box",""),Base64.NO_WRAP)),StandardCharsets.UTF_8);
    }
    private void save(String host,String token) throws Exception {
        Cipher cipher=Cipher.getInstance("AES/GCM/NoPadding");cipher.init(Cipher.ENCRYPT_MODE,key());
        if(!prefs.edit().putString("host",host).putString("iv",Base64.encodeToString(cipher.getIV(),Base64.NO_WRAP))
            .putString("box",Base64.encodeToString(cipher.doFinal(token.getBytes(StandardCharsets.UTF_8)),Base64.NO_WRAP)).commit())throw new IOException();
    }
    synchronized boolean forget(){return prefs.edit().clear().commit();}
    static boolean valid(String op,String host,String body){
        return ("claim".equals(op)||"sync".equals(op))&&SYNC_HOST.equals(host)&&body!=null&&body.length()<=MAX;
    }
    synchronized JSONObject request(String op,String host,String body) {
        HttpsURLConnection connection=null;
        try {
            if(!valid(op,host,body))throw new IOException();
            byte[] bytes=body.getBytes(StandardCharsets.UTF_8);
            if(bytes.length>MAX)throw new IOException();
            connection=(HttpsURLConnection)new URL(SYNC_URL+"/"+op).openConnection();
            connection.setRequestMethod("POST");connection.setInstanceFollowRedirects(false);
            connection.setConnectTimeout(8000);connection.setReadTimeout(25000);
            connection.setRequestProperty("Content-Type","application/json");
            if("sync".equals(op))connection.setRequestProperty("Authorization","Bearer "+session(host));
            connection.setDoOutput(true);connection.setFixedLengthStreamingMode(bytes.length);
            try(OutputStream out=connection.getOutputStream()){out.write(bytes);}
            int status=connection.getResponseCode();
            InputStream input=status==200?connection.getInputStream():connection.getErrorStream();
            if(input==null)throw new IOException();
            ByteArrayOutputStream out=new ByteArrayOutputStream();
            try(InputStream in=input){byte[] buffer=new byte[8192];for(int n;(n=in.read(buffer))!=-1;){
                if(out.size()+n>MAX)throw new IOException();out.write(buffer,0,n);
            }}
            JSONObject result=new JSONObject(out.toString("UTF-8"));
            if(status!=200)return error(status==401?"Reconnect Google Drive.":result.optString("error","Sync unavailable."));
            if("claim".equals(op)){
                String owner=result.getString("owner"),ticket=result.getString("ticket");
                String expected=new JSONObject(body).optString("owner");
                if(!owner.matches("[A-Za-z0-9_-]{43}")||!ticket.matches("[A-Za-z0-9_-]+\\.[A-Za-z0-9_-]+")||ticket.length()>2048||(!expected.isEmpty()&&!owner.equals(expected)))
                    return error("This profile is associated with another Google account.");
                save(host,ticket);
                return new JSONObject().put("host",host).put("owner",owner);
            }
            JSONObject safe=new JSONObject();
            if(result.optBoolean("unchanged"))safe.put("unchanged",true);
            else safe.put("save",result.getJSONObject("save"));
            if(result.optBoolean("delta"))safe.put("delta",true);
            if(result.opt("revision") instanceof String)safe.put("revision",result.getString("revision"));
            return safe;
        }catch(Exception ignored){return error("Sync unavailable. Local saves are safe.");}
        finally{if(connection!=null)connection.disconnect();}
    }
    private static JSONObject error(String message){try{return new JSONObject().put("error",message);}catch(Exception impossible){return new JSONObject();}}
}
