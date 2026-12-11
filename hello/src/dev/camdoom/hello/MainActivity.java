package dev.camdoom.hello;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.os.Bundle;
import android.util.Log;
import android.view.KeyEvent;
import android.widget.TextView;

public class MainActivity extends Activity {
    private static final String TAG = "HelloCam";
    private TextView text;
    private int lines = 0;

    static { System.loadLibrary("hello"); }
    private static native String nativeHello();

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        text = new TextView(this);
        text.setTextColor(Color.WHITE);
        text.setBackgroundColor(Color.BLACK);
        text.setTextSize(14);
        setContentView(text);
        log("Merhaba a6500!");
        log(nativeHello());
        log("Tuslara bas / carklari cevir. Cikis: Geri tusu ya da adb.");
    }

    @Override
    protected void onResume() {
        super.onResume();
        // Tell the camera's system UI that this app is in the foreground (see PMCADemo BaseActivity).
        Intent i = new Intent("com.android.server.DAConnectionManagerService.AppInfoReceive");
        i.putExtra("package_name", getComponentName().getPackageName());
        i.putExtra("class_name", getComponentName().getClassName());
        sendBroadcast(i);
        setAutoPowerOff(false);
    }

    @Override
    protected void onPause() {
        setAutoPowerOff(true);
        super.onPause();
    }

    private void setAutoPowerOff(boolean enable) {
        Intent i = new Intent("com.android.server.DAConnectionManagerService.apo");
        i.putExtra("apo_info", enable ? "APO/NORMAL" : "APO/NO");
        sendBroadcast(i);
    }

    private void log(String s) {
        Log.i(TAG, s);
        if (++lines > 22) { text.setText(""); lines = 1; }
        text.append(s + "\n");
    }

    private boolean key(String what, int keyCode, KeyEvent e) {
        log(what + " keyCode=" + keyCode + " scanCode=" + e.getScanCode() + " repeat=" + e.getRepeatCount());
        return true;
    }

    @Override public boolean onKeyDown(int k, KeyEvent e) {
        return key("DOWN", k, e);
    }
    @Override public boolean onKeyUp(int k, KeyEvent e) {
        key("UP  ", k, e);
        if (k == KeyEvent.KEYCODE_BACK) finish();
        return true;
    }
}
