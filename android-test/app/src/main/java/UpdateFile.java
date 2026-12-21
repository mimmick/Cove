package tv.cove.home;
import android.content.*;
import android.database.*;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import java.io.*;

public class UpdateFile extends ContentProvider {
    static Uri uri(Context c,boolean browser){
        return Uri.parse("content://"+c.getPackageName()+".update/"+(browser?"CovePlayer.apk":"Cove.apk"));
    }
    private boolean known(Uri u){return uri(getContext(),false).equals(u)||uri(getContext(),true).equals(u);}
    static final String MIME="application/vnd.android.package-archive";
    static File apk(Context c,Uri u){return new File(c.getCacheDir(),uri(c,true).equals(u)?"CovePlayer.apk":"Cove.apk");}
    public boolean onCreate(){return true;}
    public String getType(Uri u){return known(u)?MIME:null;}
    public ParcelFileDescriptor openFile(Uri u,String mode)throws FileNotFoundException{
        if(!known(u)||!"r".equals(mode))throw new FileNotFoundException();
        return ParcelFileDescriptor.open(apk(getContext(),u),ParcelFileDescriptor.MODE_READ_ONLY);
    }
    public Cursor query(Uri u,String[] p,String where,String[] args,String sort){
        if(!known(u))return null;
        MatrixCursor out=new MatrixCursor(p==null?new String[]{"_display_name","_size"}:p);
        MatrixCursor.RowBuilder row=out.newRow();
        for(String key:out.getColumnNames())row.add("_size".equals(key)?Long.valueOf(apk(getContext(),u).length()):"_display_name".equals(key)?u.getLastPathSegment():null);
        return out;
    }
    public Uri insert(Uri u,ContentValues v){throw new UnsupportedOperationException();}
    public int update(Uri u,ContentValues v,String w,String[] a){throw new UnsupportedOperationException();}
    public int delete(Uri u,String w,String[] a){throw new UnsupportedOperationException();}
}
