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
import android.view.MotionEvent;
import android.view.View;
import android.widget.*;
import java.io.File;
import java.io.FileWriter;
public class MainActivity extends Activity {
    static { System.loadLibrary("ttt2"); }
    native String nativeBoot(String gameInfo);
    native void nativeInput(int button, boolean down);
    native void nativeAxes(float lx,float ly,float rx,float ry,float lt,float rt);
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
        String[] names={"◀","▲","▼","▶","1","2","3","4","TAG","START"}; int[] bits={4,1,2,8,16,32,64,128,256,512};
        for(int i=0;i<names.length;i++){ Button btn=new Button(this); btn.setText(names[i]); btn.setAlpha(0.75f); final int bit=bits[i]; final String n=names[i];
            btn.setOnTouchListener((v,e)->{ if(e.getAction()==MotionEvent.ACTION_DOWN){ nativeInput(bit,true); say("touch down "+n); }
                else if(e.getAction()==MotionEvent.ACTION_UP||e.getAction()==MotionEvent.ACTION_CANCEL) nativeInput(bit,false); return true; });
            touch.addView(btn); }
        root.addView(touch,new FrameLayout.LayoutParams(-1,-2,Gravity.BOTTOM));
        setContentView(root);
        SharedPreferences p=getPreferences(0); gameInfo=p.getString("game","not selected");
        say("[ttt2-runtime-v1] launcher ready"); say("game folder: "+gameInfo); say("saves: "+getFilesDir().getAbsolutePath()+"/saves");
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
    int padBit(int code){ switch(code){ case KeyEvent.KEYCODE_DPAD_UP: return 1; case KeyEvent.KEYCODE_DPAD_DOWN: return 2;
        case KeyEvent.KEYCODE_DPAD_LEFT: return 4; case KeyEvent.KEYCODE_DPAD_RIGHT: return 8;
        case KeyEvent.KEYCODE_BUTTON_X: return 16; case KeyEvent.KEYCODE_BUTTON_Y: return 32;
        case KeyEvent.KEYCODE_BUTTON_A: return 64; case KeyEvent.KEYCODE_BUTTON_B: return 128;
        case KeyEvent.KEYCODE_BUTTON_R1: return 256; case KeyEvent.KEYCODE_BUTTON_START: return 512;
        case KeyEvent.KEYCODE_BUTTON_SELECT: return 1024; case KeyEvent.KEYCODE_BUTTON_L1: return 2048;
        case KeyEvent.KEYCODE_BUTTON_L2: return 4096; case KeyEvent.KEYCODE_BUTTON_R2: return 8192;
        case KeyEvent.KEYCODE_BUTTON_THUMBL: return 16384; case KeyEvent.KEYCODE_BUTTON_THUMBR: return 32768;
        default: return 0; } }
    @Override public boolean onKeyDown(int code,KeyEvent e){ int bit=padBit(code); if(bit!=0){ nativeInput(bit,true); say("pad down "+code); return true; } return super.onKeyDown(code,e); }
    @Override public boolean onKeyUp(int code,KeyEvent e){ int bit=padBit(code); if(bit!=0){ nativeInput(bit,false); return true; } return super.onKeyUp(code,e); }
    @Override public boolean onGenericMotionEvent(MotionEvent e){
        if((e.getSource()&android.view.InputDevice.SOURCE_JOYSTICK)==android.view.InputDevice.SOURCE_JOYSTICK){
            nativeAxes(e.getAxisValue(MotionEvent.AXIS_X),e.getAxisValue(MotionEvent.AXIS_Y),
                e.getAxisValue(MotionEvent.AXIS_Z),e.getAxisValue(MotionEvent.AXIS_RZ),
                e.getAxisValue(MotionEvent.AXIS_LTRIGGER),e.getAxisValue(MotionEvent.AXIS_RTRIGGER));
            return true; }
        return super.onGenericMotionEvent(e); }
}
