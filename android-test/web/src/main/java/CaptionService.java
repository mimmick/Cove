package tv.cove.browser;

import android.app.*;
import android.content.*;
import android.media.*;
import android.media.projection.*;
import android.os.*;
import java.io.*;
import java.net.*;
import java.security.*;
import java.util.concurrent.*;

public final class CaptionService extends Service {
    private static native long openModel(String path);
    private static native void closeModel(long h);
    private static native byte[] english(long h,short[] pcm);
    private static final String HASH="818710568da3ca15689e31a743197b520007872ff9576237bda97bd1b469c3d7";
    private static final ExecutorService decoder=Executors.newSingleThreadExecutor();
    private final Handler main=new Handler(Looper.getMainLooper());
    private final ArrayBlockingQueue<short[]> latest=new ArrayBlockingQueue<>(1);
    private final ArrayBlockingQueue<short[]> free=new ArrayBlockingQueue<>(3);
    private MediaProjection projection;
    private ResultReceiver sink;
    private volatile boolean stopped;
    private volatile AudioRecord recorder;
    private volatile HttpURLConnection http;
    private Thread reader;
    static File model(Context c){return new File(c.getFilesDir(),"multilingual-q5.bin");}
    public IBinder onBind(Intent i){return null;}
    private void send(int code,String s){
        if(sink==null)return;
        Bundle b=new Bundle();b.putString("line",s);sink.send(code,b);
    }
    public int onStartCommand(Intent i,int flags,int start){
        if(i==null||sink!=null){stopSelf();return START_NOT_STICKY;}
        sink=i.getParcelableExtra("sink");
        try{
            getSystemService(NotificationManager.class).createNotificationChannel(
                new NotificationChannel("livecc","Live English captions",NotificationManager.IMPORTANCE_LOW));
            PendingIntent off=PendingIntent.getService(this,1,new Intent(this,CaptionService.class).setAction("stop"),PendingIntent.FLAG_IMMUTABLE);
            startForeground(76,new Notification.Builder(this,"livecc").setSmallIcon(android.R.drawable.ic_media_play)
                .setContentTitle("Cove • English captions").setContentText("Processing browser playback locally")
                .addAction(new Notification.Action.Builder(android.R.drawable.ic_media_pause,"Stop",off).build()).build());
            projection=getSystemService(MediaProjectionManager.class).getMediaProjection(Activity.RESULT_OK,(Intent)i.getParcelableExtra("grant"));
            projection.registerCallback(new MediaProjection.Callback(){public void onStop(){stopSelf();}},main);
            decoder.execute(this::run);
        }catch(RuntimeException e){fail("Playback capture unavailable on this TV");}
        return START_NOT_STICKY;
    }
    private void fail(String msg){main.post(()->{if(!stopped){send(2,msg);stopSelf();}});}
    private File prepare()throws Exception{
        File file=model(this),tmp=new File(getFilesDir(),"cc.part");
        boolean fetch=!file.isFile();
        MessageDigest digest=MessageDigest.getInstance("SHA-256");
        if(fetch){
            send(0,"Downloading language model…");
            http=(HttpURLConnection)new URL("https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-tiny-q5_1.bin").openConnection();
            http.setConnectTimeout(15000);http.setReadTimeout(20000);
        }
        try(InputStream in=fetch?http.getInputStream():new FileInputStream(file);
            OutputStream out=fetch?new FileOutputStream(tmp):null){
            byte[] buf=new byte[32768];int n,total=0;
            while((n=in.read(buf))!=-1){
                if(stopped||(total+=n)>35000000)throw new IOException();
                digest.update(buf,0,n);if(fetch)out.write(buf,0,n);
            }
        }finally{if(http!=null)http.disconnect();}
        StringBuilder hex=new StringBuilder();
        for(byte b:digest.digest())hex.append(String.format(java.util.Locale.ROOT,"%02x",b&255));
        if(!HASH.contentEquals(hex)){(fetch?tmp:file).delete();throw new IOException();}
        if(fetch&&!tmp.renameTo(file))throw new IOException();
        return file;
    }
    private void run(){
        long h=0;
        try{
            if(stopped)return;
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND);
            System.loadLibrary("covecc");
            File f=prepare();if(stopped)return;
            send(0,"Loading English captions…");
            h=openModel(f.getAbsolutePath());if(h==0)throw new IOException();
            if(stopped)return;
            AudioPlaybackCaptureConfiguration cfg=new AudioPlaybackCaptureConfiguration.Builder(projection)
                .addMatchingUid(android.os.Process.myUid()).addMatchingUsage(AudioAttributes.USAGE_MEDIA).build();
            recorder=new AudioRecord.Builder().setAudioPlaybackCaptureConfig(cfg)
                .setAudioFormat(new AudioFormat.Builder().setSampleRate(16000).setChannelMask(AudioFormat.CHANNEL_IN_MONO)
                .setEncoding(AudioFormat.ENCODING_PCM_16BIT).build()).setBufferSizeInBytes(64000).build();
            if(stopped)return;
            recorder.startRecording();
            for(int i=0;i<3;i++)free.add(new short[64000]);
            reader=new Thread(this::readAudio,"CovePlayback");reader.start();
            send(0,"Listening for speech…");
            while(!stopped){
                short[] chunk=latest.poll(500,TimeUnit.MILLISECONDS);if(chunk==null)continue;
                byte[] text=english(h,chunk);
                free.offer(chunk);
                if(text==null)throw new IOException();
                if(!stopped)send(0,new String(text,"UTF-8").trim());
            }
        }catch(Exception|LinkageError e){fail("Could not start captions. Check model download and playback capture.");}
        finally{
            if(recorder!=null){try{recorder.stop();}catch(RuntimeException ignored){}recorder.release();}
            if(h!=0)closeModel(h);
        }
    }
    private void readAudio(){
        try{
            int silent=0;
            while(!stopped){
                short[] a=free.poll();if(a==null)a=latest.poll();
                if(a==null)continue;
                int n=0;
                while(!stopped&&n<a.length){
                    int r=recorder.read(a,n,a.length-n);if(r<=0)throw new IOException();n+=r;
                }
                if(stopped)return;
                boolean muted=true;for(short x:a)if(x!=0){muted=false;break;}
                silent=muted?silent+1:0;
                if(silent==4)send(0,"No audio detected • This player may block capture");
                short[] old=latest.poll();if(old!=null)free.offer(old);
                latest.offer(a);
            }
        }catch(Exception e){fail("Playback audio unavailable");}
    }
    public void onDestroy(){
        stopped=true;
        if(projection!=null)projection.stop();
        if(reader!=null)reader.interrupt();
        send(1,"");super.onDestroy();
    }
}
