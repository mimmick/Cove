package tv.cove.browser;

import tv.cove.input.Popup;
import android.app.AlertDialog;
import android.graphics.Color;
import android.view.*;
import android.widget.*;

/** The list a website's dropdown opens. Drawn by Cove, so every remote and controller can use it. */
final class ChoiceBox {
    interface Chosen { void at(int[] rows); }
    /** Calls back once: with the chosen rows, or with null when nothing was chosen. */
    static AlertDialog show(BrowserActivity a,String title,String[] names,boolean[] on,boolean[] off,boolean multiple,Chosen done){
        a.stopMotion();a.cancelHold();
        boolean[] picked=on.clone(),answered={false};
        int first=-1;
        for(int i=on.length-1;i>=0;i--)if(on[i])first=i;
        AlertDialog.Builder box=new AlertDialog.Builder(a);
        if(title!=null&&!title.isEmpty())box.setTitle(title);
        ArrayAdapter<String> rows=new ArrayAdapter<String>(a,multiple?android.R.layout.simple_list_item_multiple_choice:android.R.layout.simple_list_item_single_choice,names){
            @Override public boolean areAllItemsEnabled(){return false;}
            @Override public boolean isEnabled(int i){return !off[i];}
            @Override public View getView(int i,View old,ViewGroup parent){
                TextView v=(TextView)super.getView(i,old,parent);v.setTextColor(off[i]?0xff8a94a3:Color.WHITE);return v;
            }
        };
        box.setAdapter(rows,null).setNegativeButton("Cancel",null);
        if(multiple)box.setPositiveButton("Done",(d,i)->{
            int n=0;for(boolean p:picked)if(p)n++;
            int[] at=new int[n];n=0;
            for(int r=0;r<picked.length;r++)if(picked[r])at[n++]=r;
            answered[0]=true;done.at(at);
        });
        AlertDialog dialog=Popup.inputs(box.create());
        dialog.setOnDismissListener(d->{if(!answered[0]){answered[0]=true;done.at(null);}});
        ListView list=dialog.getListView();
        list.setChoiceMode(multiple?ListView.CHOICE_MODE_MULTIPLE:ListView.CHOICE_MODE_SINGLE);
        list.setOnItemClickListener((l,v,i,id)->{
            if(multiple){picked[i]=list.isItemChecked(i);return;}
            answered[0]=true;dialog.dismiss();done.at(new int[]{i});
        });
        dialog.show();
        for(int i=0;i<on.length;i++)if(on[i])list.setItemChecked(i,true);
        list.requestFocus();
        if(first>=0)list.setSelection(first);
        return dialog;
    }
}
