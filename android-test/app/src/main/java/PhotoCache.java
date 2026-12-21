package tv.cove.home;

import java.io.*;
import java.net.*;
import java.util.*;

/** Read-through cache for the fixed public archive. Local photos never enter this cache. */
final class PhotoCache {
    private static final int MAX_IMAGE=5*1024*1024;
    private static final long LIMIT=40L*1024*1024;
    interface Downloader {void copy(String url,OutputStream out)throws IOException;}
    private static String key(String url){
        return UUID.nameUUIDFromBytes(url.getBytes(java.nio.charset.StandardCharsets.UTF_8)).toString()+".img";
    }
    static void download(String address,OutputStream out)throws IOException{
        for(int redirects=0;redirects<4;redirects++){
            URL u=new URL(address);
            if(!"https".equals(u.getProtocol())||!u.getHost().endsWith(".googleusercontent.com")||u.getUserInfo()!=null||u.getPort()!=-1)
                throw new IOException("Unexpected photo host");
            HttpURLConnection c=(HttpURLConnection)u.openConnection();
            c.setConnectTimeout(2200);c.setReadTimeout(3000);
            c.setInstanceFollowRedirects(false);
            try{
                int status=c.getResponseCode();
                if(status>=301&&status<=308&&c.getHeaderField("Location")!=null){
                    address=new URL(u,c.getHeaderField("Location")).toString();continue;
                }
                String type=c.getContentType();
                if(status!=200||type==null||!type.startsWith("image/")||c.getContentLength()>MAX_IMAGE)
                    throw new IOException("Invalid photo response");
                try(InputStream in=c.getInputStream()){
                    byte[] chunk=new byte[16384];int size=0;
                    for(int n;(n=in.read(chunk))!=-1;){
                        if((size+=n)>MAX_IMAGE)throw new IOException("Image too large");
                        out.write(chunk,0,n);
                    }
                    if(size==0||(c.getContentLength()>0&&size!=c.getContentLength()))throw new IOException("Incomplete photo");
                }
                return;
            }finally{c.disconnect();}
        }
        throw new IOException("Redirect limit");
    }
    static synchronized InputStream open(File root,String url,Downloader source)throws IOException{
        File dir=new File(root,"gallery-v1");
        if(!dir.isDirectory()&&!dir.mkdirs())throw new IOException("No cache");
        File dest=new File(dir,key(url));
        if(dest.isFile()&&dest.length()>0&&System.currentTimeMillis()-dest.lastModified()<30L*86400000){
            dest.setLastModified(System.currentTimeMillis());
            return new FileInputStream(dest);
        }
        File temp=new File(dir,"pending");
        try{
            try(OutputStream out=new BufferedOutputStream(new FileOutputStream(temp))){source.copy(url,out);}
            if(temp.length()==0||!temp.renameTo(dest))throw new IOException("Photo not saved");
        }finally{temp.delete();}
        File[] all=dir.listFiles();
        if(all!=null){
            Arrays.sort(all,(a,b)->Long.compare(b.lastModified(),a.lastModified()));
            long bytes=dest.length();
            for(File f:all)if(!f.equals(dest)&&(bytes+=f.length())>LIMIT)f.delete();
        }
        return new FileInputStream(dest);
    }
}
