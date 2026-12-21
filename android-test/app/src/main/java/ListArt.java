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
            byte[] raw=MediaCatalog.fetch("https://images.metahub.space/"+(wide?"background/medium/":"poster/small/")+id+"/img",2500000);
            BitmapFactory.Options opts=new BitmapFactory.Options();opts.inJustDecodeBounds=true;
            BitmapFactory.decodeByteArray(raw,0,raw.length,opts);
            if(opts.outWidth<=0||opts.outHeight<=0)throw new IOException();
            opts.inJustDecodeBounds=false;opts.inSampleSize=1;
            while(Math.max(opts.outWidth,opts.outHeight)/opts.inSampleSize>(wide?1040:480))opts.inSampleSize*=2;
            Bitmap bmp=BitmapFactory.decodeByteArray(raw,0,raw.length,opts);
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
