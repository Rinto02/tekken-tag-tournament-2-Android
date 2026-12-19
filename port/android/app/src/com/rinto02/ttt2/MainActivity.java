package com.rinto02.ttt2;
import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.widget.*;
import java.io.File;
import java.io.FileWriter;
public class MainActivity extends Activity {
    static { System.loadLibrary("ttt2"); }
    native String nativeBoot(String gameInfo);
    TextView log; String gameInfo = "not selected"; LinearLayout touch;
    void say(String s){ log.append(s+"\n"); try{ FileWriter w=new FileWriter(new File(getFilesDir(),"log.txt"),true); w.write(s+"\n"); w.close(); }catch(Exception ignored){} }
    @Override protected void onCreate(Bundle b){ super.onCreate(b);
        FrameLayout root=new FrameLayout(this); root.setBackgroundColor(Color.rgb(12,8,10));
        LinearLayout col=new LinearLayout(this); col.setOrientation(LinearLayout.VERTICAL); col.setPadding(48,32,48,32);
        TextView title=new TextView(this); title.setText("TEKKEN TAG TOURNAMENT 2"); title.setTextColor(Color.rgb(255,90,40)); title.setTextSize(30); col.addView(title);
        TextView sub=new TextView(this); sub.setText("Native Android port  •  own launcher  •  private saves"); sub.setTextColor(Color.LTGRAY); col.addView(sub);
        LinearLayout row=new LinearLayout(this);
        Button pick=new Button(this); pick.setText("Pick game folder");
        pick.setOnClickListener(v->{ Intent i=new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE); i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION); startActivityForResult(i,1); });
        Button play=new Button(this); play.setText("PLAY");
        play.setOnClickListener(v-> new Thread(()->{ String r=nativeBoot(gameInfo); runOnUiThread(()->say(r)); }).start());
        Button touchBtn=new Button(this); touchBtn.setText("Touch controls");
        touchBtn.setOnClickListener(v-> touch.setVisibility(touch.getVisibility()==View.VISIBLE?View.GONE:View.VISIBLE));
        row.addView(pick); row.addView(play); row.addView(touchBtn); col.addView(row);
        log=new TextView(this); log.setTextColor(Color.WHITE); log.setTextSize(13);
        ScrollView sc=new ScrollView(this); sc.addView(log); col.addView(sc,new LinearLayout.LayoutParams(-1,0,1));
        root.addView(col);
        touch=new LinearLayout(this); touch.setOrientation(LinearLayout.HORIZONTAL); touch.setGravity(Gravity.BOTTOM); touch.setVisibility(View.GONE);
        for(String n:new String[]{"◀","▲","▼","▶","1","2","3","4","TAG","START"}){ Button btn=new Button(this); btn.setText(n); btn.setAlpha(0.75f); btn.setOnClickListener(v->say("touch "+n)); touch.addView(btn); }
        root.addView(touch,new FrameLayout.LayoutParams(-1,-2,Gravity.BOTTOM));
        setContentView(root);
        SharedPreferences p=getPreferences(0); gameInfo=p.getString("game","not selected");
        say("[ttt2-native-v1] launcher ready"); say("game folder: "+gameInfo); say("saves: "+getFilesDir().getAbsolutePath()+"/saves");
        new File(getFilesDir(),"saves").mkdirs();
    }
    @Override protected void onActivityResult(int req,int res,Intent data){ super.onActivityResult(req,res,data);
        if(req!=1||res!=RESULT_OK||data==null) return; Uri uri=data.getData();
        try{ getContentResolver().takePersistableUriPermission(uri,Intent.FLAG_GRANT_READ_URI_PERMISSION); }catch(Exception ignored){}
        StringBuilder names=new StringBuilder(); boolean xex=false;
        try{ String doc=DocumentsContract.getTreeDocumentId(uri); Uri children=DocumentsContract.buildChildDocumentsUriUsingTree(uri,doc);
            Cursor c=getContentResolver().query(children,new String[]{DocumentsContract.Document.COLUMN_DISPLAY_NAME},null,null,null);
            if(c!=null){ while(c.moveToNext()){ String n=c.getString(0); names.append(n).append(' '); if(n!=null&&n.toLowerCase().endsWith(".xex")) xex=true; } c.close(); }
        }catch(Exception e){ names.append("list failed: ").append(e.getMessage()); }
        gameInfo=uri+" files: "+names+(xex?" [xex found]":" [no .xex in top folder]");
        getPreferences(0).edit().putString("game",gameInfo).apply(); say("picked: "+gameInfo);
    }
    @Override public boolean onKeyDown(int code,KeyEvent e){ say("gamepad/key "+code); return super.onKeyDown(code,e); }
}
