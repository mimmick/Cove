package tv.cove.browser;

// The My List titles sent by the launcher, one per line: id, name, season, episode, counts. Season 0 is a movie.
final class ShelfList {
    final String[] rows;
    /** Which of the texts named the other title. */
    int from;
    ShelfList(String data){rows=data==null||data.isEmpty()?new String[0]:data.split("\n");}
    private String part(int row,int column){
        String[] p=rows[row].split("\t",-1);return column<p.length?p[column]:"";
    }
    private int number(int row,int column){
        try{return Math.max(0,Integer.parseInt(part(row,column)));}catch(NumberFormatException e){return 0;}
    }
    String id(int row){return part(row,0);}
    String name(int row){return part(row,1);}
    int season(int row){return number(row,2);}
    int episode(int row){return number(row,3);}
    /** Episodes per season, such as 1:7,2:13, as the JSON the playback strip reads. */
    String counts(int row){
        String s=part(row,4);
        return s.matches("(\\d+:\\d+)(,\\d+:\\d+)*")?"{\""+s.replace(":","\":").replace(",",",\"")+"}":"{}";
    }
    /** The one other title the page clearly names, or -1. */
    int named(String own,String... texts){
        int hit=-1;String best="";
        String mine=EpisodeGuide.flat(own);
        for(int at=0;at<texts.length;at++){
            String text=texts[at];
            if(text==null||text.isEmpty())continue;
            if(EpisodeGuide.titled(mine,text))return -1;
            for(int i=0;i<rows.length;i++){
                String name=EpisodeGuide.flat(name(i));
                if(name.length()<=best.length()||mine.contains(name)||!EpisodeGuide.titled(name,text))continue;
                hit=i;best=name;from=at;
            }
        }
        return hit;
    }
}
