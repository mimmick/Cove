package tv.cove.home;
import android.content.*;
import android.database.*;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import java.io.*;

public class UpdateFile extends ContentProvider {
    private static String name(Release.App app){
        return app==Release.App.HOME?"Cove.apk":app==Release.App.PLAYER?"CovePlayer.apk":"CoveGame.apk";
    }
    static Uri uri(Context c,Release.App app){return Uri.parse("content://"+c.getPackageName()+".update/"+name(app));}
    private static Release.App app(Context c,Uri u){
        for(Release.App app:Release.App.values())if(uri(c,app).equals(u))return app;
        return null;
    }
    private boolean known(Uri u){return app(getContext(),u)!=null;}
    static final String MIME="application/vnd.android.package-archive";
    static File apk(Context c,Release.App app){return new File(c.getCacheDir(),name(app));}
    public boolean onCreate(){return true;}
    public String getType(Uri u){return known(u)?MIME:null;}
    public ParcelFileDescriptor openFile(Uri u,String mode)throws FileNotFoundException{
        if(!known(u)||!"r".equals(mode))throw new FileNotFoundException();
        return ParcelFileDescriptor.open(apk(getContext(),app(getContext(),u)),ParcelFileDescriptor.MODE_READ_ONLY);
    }
    public Cursor query(Uri u,String[] p,String where,String[] args,String sort){
        if(!known(u))return null;
        MatrixCursor out=new MatrixCursor(p==null?new String[]{"_display_name","_size"}:p);
        MatrixCursor.RowBuilder row=out.newRow();
        for(String key:out.getColumnNames())row.add("_size".equals(key)?Long.valueOf(apk(getContext(),app(getContext(),u)).length()):"_display_name".equals(key)?u.getLastPathSegment():null);
        return out;
    }
    public Uri insert(Uri u,ContentValues v){throw new UnsupportedOperationException();}
    public int update(Uri u,ContentValues v,String w,String[] a){throw new UnsupportedOperationException();}
    public int delete(Uri u,String w,String[] a){throw new UnsupportedOperationException();}
}
