package com.gevr.port;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * The Steam Frame build on a Meta headset (WrongDevice): a flat panel saying
 * which build to install, with the download page and Quit. Declared only in the
 * frame flavor's manifest, without the VR categories, so Horizon OS shows it as
 * a panel; MainActivity finishes before the game starts.
 */
public class WrongDeviceActivity extends Activity {
    private static final String TAG = "GEVR";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Log.w(TAG, "WrongDevice: the Steam Frame build on a Meta headset; not starting");

        final int pad = dp(24);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER_HORIZONTAL);
        box.setPadding(pad, pad, pad, pad);

        TextView title = new TextView(this);
        title.setText("Wrong version for this headset");
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 22);
        title.setGravity(Gravity.CENTER);
        box.addView(title);

        TextView body = new TextView(this);
        body.setText("This is GoldenEye VR for the Steam Frame. On a Meta Quest, uninstall it and install "
                + "GoldenEye VR for Quest instead (goldeneyevr.com or SideQuest). Your ROM goes in the "
                + "Quest version's own folder.");
        body.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        body.setGravity(Gravity.CENTER);
        body.setPadding(0, dp(16), 0, dp(16));
        box.addView(body);

        Button get = new Button(this);
        get.setText("Get GoldenEye VR for Quest");
        get.setOnClickListener(v -> {
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(WrongDevice.QUEST_DOWNLOAD)));
            } catch (Exception e) {
                Log.w(TAG, "WrongDevice: no browser for " + WrongDevice.QUEST_DOWNLOAD, e);
            }
        });
        box.addView(get);

        Button quit = new Button(this);
        quit.setText("Quit");
        quit.setOnClickListener(v -> finishAndRemoveTask());
        box.addView(quit);

        setContentView(box);
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }
}
