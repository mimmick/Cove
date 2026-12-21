package tv.cove.home;
import android.graphics.*;
import android.util.Base64;
import java.io.*;
import java.util.*;

final class ListArt {
    static String load(File root,String id,boolean wide)throws Exception{
        if(!MediaCatalog.valid(id))throw new IOException();
        File dir=new File(root,"my-list");dir.mkdirs();
        File file=new File(dir,id+(wide?"-wide":"")+".jpg");
        byte[] bytes=null;
        if(file.isFile()){
            try{bytes=MediaCatalog.read(new FileInputStream(file),500000);file.setLastModified(System.currentTimeMillis());}
            catch(IOException bad){file.delete();}
        }
        if(bytes==null){
            File source=File.createTempFile("img", ".part",dir);
            Bitmap bmp;
            try{
                java.net.HttpURLConnection conn=(java.net.HttpURLConnection)new java.net.URL("https://images.metahub.space/"+(wide?"background/medium/":"poster/small/")+id+"/img").openConnection();
                conn.setConnectTimeout(6500);conn.setReadTimeout(9500);
                try(InputStream in=conn.getInputStream();OutputStream stream=new FileOutputStream(source)){
                    byte[] buf=new byte[16384];int total=0,n;
                    while((n=in.read(buf))!=-1){if((total+=n)>2500000)throw new IOException();stream.write(buf,0,n);}
                }finally{conn.disconnect();}
                BitmapFactory.Options opts=new BitmapFactory.Options();opts.inJustDecodeBounds=true;
                BitmapFactory.decodeFile(source.getPath(),opts);
                if(opts.outWidth<=0||opts.outHeight<=0)throw new IOException();
                opts.inJustDecodeBounds=false;opts.inSampleSize=1;
                boolean compact=!android.os.Process.is64Bit();
                int edge=compact?(wide?896:416):(wide?1040:480);
                if(compact)opts.inPreferredConfig=Bitmap.Config.RGB_565;
                while(Math.max(opts.outWidth,opts.outHeight)/opts.inSampleSize>edge)opts.inSampleSize*=2;
                bmp=BitmapFactory.decodeFile(source.getPath(),opts);
            }finally{source.delete();}
            if(bmp==null)throw new IOException();
            ByteArrayOutputStream out=new ByteArrayOutputStream();
            try{if(!bmp.compress(Bitmap.CompressFormat.JPEG,82,out))throw new IOException();}finally{bmp.recycle();}
            bytes=out.toByteArray();
            try{
                File tmp=new File(dir,"writing.tmp");
                try(FileOutputStream dest=new FileOutputStream(tmp)){dest.write(bytes);}
                tmp.renameTo(file);
                File[] files=dir.listFiles();
                if(files!=null){
                    long size=0;for(File f:files)size+=f.length();
                    if(size>24*1024*1024){
                        Arrays.sort(files,(a,b)->Long.compare(a.lastModified(),b.lastModified()));
                        for(File f:files){long len=f.length();if(f.delete())size-=len;if(size<=21*1024*1024)break;}
                    }
                }
            }catch(IOException ignored){}
        }
        return Base64.encodeToString(bytes,Base64.NO_WRAP);
    }
}
