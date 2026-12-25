package tv.cove.input;

import java.util.Arrays;

/** Buttons held right now, each with the device holding it, oldest first. Two devices can hold the same button. */
public final class Presses {
    private long[] held=new long[8];
    private int count;
    private static long id(int device,int key){return (long)device<<32|key&0xffffffffL;}
    private int find(long id){for(int i=0;i<count;i++)if(held[i]==id)return i;return -1;}
    private void drop(int i){System.arraycopy(held,i+1,held,i,--count-i);}
    /** Adds the press as the newest. */
    public void add(int device,int key){
        remove(device,key);
        if(count==held.length)held=Arrays.copyOf(held,count*2);
        held[count++]=id(device,key);
    }
    /** True when this device was holding it. */
    public boolean remove(int device,int key){int i=find(id(device,key));if(i>=0)drop(i);return i>=0;}
    public boolean has(int device,int key){return find(id(device,key))>=0;}
    /** Drops everything a device holds. True when it held something. */
    public boolean forget(int device){
        int before=count;
        for(int i=count-1;i>=0;i--)if((int)(held[i]>>32)==device)drop(i);
        return count<before;
    }
    public boolean isEmpty(){return count==0;}
    public int device(){return (int)(held[count-1]>>32);}
    public int key(){return (int)held[count-1];}
    public void clear(){count=0;}
}
