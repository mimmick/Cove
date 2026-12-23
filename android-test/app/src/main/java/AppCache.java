package tv.cove.home;

import java.io.*;
import java.util.*;

/** Finished tiles from the last scan. Home opens from these while Android is asked for changes. */
final class AppCache {
    private static final int FORMAT=1,MAX_ENTRIES=2000,MAX_JSON=2*1024*1024;
    static final class Entry {
        final String id,activity,json;
        final boolean leanback;
        final long updated;
        Entry(String id,String activity,boolean leanback,long updated,String json){
            this.id=id;this.activity=activity;this.leanback=leanback;this.updated=updated;this.json=json;
        }
        boolean matches(String activity,boolean leanback,long updated){
            return this.updated==updated&&this.leanback==leanback&&this.activity.equals(activity);
        }
    }
    private final File file;
    // A system update or language change can alter built-in icons and labels without a package update.
    private final String owner;
    AppCache(File dir,String owner){file=new File(dir,"apps.bin");this.owner=owner;}

    /** Entries keep their scan order. Any damaged or outdated file is treated as empty. */
    Map<String,Entry> read(){
        Map<String,Entry> out=new LinkedHashMap<>();
        try(DataInputStream in=new DataInputStream(new BufferedInputStream(new FileInputStream(file),65536))){
            if(in.readInt()!=FORMAT||!in.readUTF().equals(owner))return out;
            int count=in.readInt();
            if(count<0||count>MAX_ENTRIES)return out;
            for(int i=0;i<count;i++){
                String id=in.readUTF(),activity=in.readUTF();
                boolean leanback=in.readBoolean();
                long updated=in.readLong();
                int size=in.readInt();
                if(size<2||size>MAX_JSON)throw new IOException();
                byte[] json=new byte[size];in.readFully(json);
                out.put(id,new Entry(id,activity,leanback,updated,new String(json,"UTF-8")));
            }
            return out;
        }catch(IOException missing){return new LinkedHashMap<>();}
    }
    void write(Collection<Entry> entries){
        File next=new File(file.getPath()+".new");
        try{
            try(FileOutputStream raw=new FileOutputStream(next);DataOutputStream out=new DataOutputStream(new BufferedOutputStream(raw,65536))){
                out.writeInt(FORMAT);out.writeUTF(owner);out.writeInt(entries.size());
                for(Entry e:entries){
                    byte[] json=e.json.getBytes("UTF-8");
                    out.writeUTF(e.id);out.writeUTF(e.activity);out.writeBoolean(e.leanback);
                    out.writeLong(e.updated);out.writeInt(json.length);out.write(json);
                }
                out.flush();raw.getFD().sync();
            }
            if(!next.renameTo(file))next.delete();
        }catch(IOException full){next.delete();}
    }
    static String list(Collection<Entry> entries){
        int size=2;for(Entry e:entries)size+=e.json.length()+1;
        StringBuilder out=new StringBuilder(size).append('[');
        for(Entry e:entries){if(out.length()>1)out.append(',');out.append(e.json);}
        return out.append(']').toString();
    }
}
