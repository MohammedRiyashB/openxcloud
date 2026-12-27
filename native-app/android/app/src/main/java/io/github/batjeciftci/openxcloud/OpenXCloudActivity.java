package io.github.batjeciftci.openxcloud;

import android.app.UiModeManager;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;
import android.content.res.Configuration;
import android.graphics.PixelFormat;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkInfo;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.KeyEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.RelativeLayout;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.Locale;
import java.util.TimeZone;

public class OpenXCloudActivity extends SDLActivity {
    private static final String TAG = "OpenXCloud";
    private static final String ASSET_STAMP_FILE = ".assets_stamp";

    private static volatile OpenXCloudActivity sInstance = null;

    private SurfaceView mVideoSurface = null;
    private volatile boolean mDebugDiagnosticsRequested = false;

    private static native void nativeSetVideoSurface(Surface surface);

    @Override
    protected String[] getLibraries() {
        // Load libc++_shared explicitly first for Android 5.0-5.1 (API 21-22) linker compatibility.
        return new String[] {
            "c++_shared",
            "SDL2",
            "main"
        };
    }

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        SDLSurface surface = super.createSDLSurface(context);
        // Layer the translucent SDL2 GLES2 UI above the dedicated hardware video SurfaceView.
        surface.setZOrderMediaOverlay(true);
        surface.getHolder().setFormat(PixelFormat.TRANSLUCENT);
        return surface;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        sInstance = this;
        updateDebugFlagFromIntent(getIntent());
        extractBundledAssets();
        super.onCreate(savedInstanceState);

        if (mBrokenLibraries || mLayout == null) {
            return;
        }

        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        applyImmersiveMode();
        if (Build.VERSION.SDK_INT >= 33) {
            Api33BackHelper.register(this);
        }

        mVideoSurface = new SurfaceView(this);
        mVideoSurface.setFocusable(false);
        mVideoSurface.setFocusableInTouchMode(false);
        mVideoSurface.getHolder().addCallback(new SurfaceHolder.Callback() {
            @Override
            public void surfaceCreated(SurfaceHolder holder) {
                nativeSetVideoSurface(holder.getSurface());
            }

            @Override
            public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
                nativeSetVideoSurface(holder.getSurface());
            }

            @Override
            public void surfaceDestroyed(SurfaceHolder holder) {
                nativeSetVideoSurface(null);
            }
        });

        RelativeLayout.LayoutParams params = new RelativeLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT);
        mLayout.addView(mVideoSurface, 0, params);
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        updateDebugFlagFromIntent(intent);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            applyImmersiveMode();
        }
    }

    private void applyImmersiveMode() {
        Window window = getWindow();
        if (window == null) return;
        if (Build.VERSION.SDK_INT >= 30) {
            Api30InsetsHelper.apply(window);
        } else {
            applyLegacyImmersiveMode(window);
        }
    }

    @SuppressWarnings("deprecation")
    private static void applyLegacyImmersiveMode(Window window) {
        View decor = window.getDecorView();
        if (decor == null) return;
        decor.setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
    }

    @Override
    protected void onDestroy() {
        if (!mBrokenLibraries) {
            try {
                nativeSetVideoSurface(null);
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
        if (sInstance == this) {
            sInstance = null;
        }
        super.onDestroy();
    }

    @Override
    public void onBackPressed() {
        // Back navigation is handled inside the SDL TV shell via SDL_SCANCODE_AC_BACK.
        if (mBrokenLibraries) {
            super.onBackPressed();
        }
    }

    private void updateDebugFlagFromIntent(Intent intent) {
        if (!BuildConfig.DEBUG) {
            mDebugDiagnosticsRequested = false;
            return;
        }
        mDebugDiagnosticsRequested = intent != null && intent.getBooleanExtra("xc_debug", false);
    }

    private void extractBundledAssets() {
        File filesDir = getFilesDir();
        if (filesDir == null) return;

        File confDir = new File(filesDir, "conf");
        if (!confDir.exists()) {
            confDir.mkdirs();
        }

        String stamp = BuildConfig.VERSION_NAME + ":" + BuildConfig.VERSION_CODE;
        File stampFile = new File(filesDir, ASSET_STAMP_FILE);
        String[] assets = new String[] {
            "ca-certificates.crt",
            "fonts/DejaVuSans.ttf",
            "logo.png"
        };

        boolean needsCopy = !stampMatches(stampFile, stamp);
        if (!needsCopy) {
            for (String rel : assets) {
                if (!new File(filesDir, rel).isFile()) {
                    needsCopy = true;
                    break;
                }
            }
        }
        if (!needsCopy) return;

        AssetManager am = getAssets();
        boolean allOk = true;
        for (String rel : assets) {
            if (!copyAsset(am, rel, new File(filesDir, rel))) {
                allOk = false;
            }
        }
        if (allOk) {
            writeStamp(stampFile, stamp);
        }
    }

    private static boolean stampMatches(File stampFile, String expected) {
        if (!stampFile.isFile()) return false;
        try (InputStream in = new java.io.FileInputStream(stampFile)) {
            byte[] buf = new byte[128];
            int n = in.read(buf);
            if (n <= 0) return false;
            String actual = new String(buf, 0, n, StandardCharsets.UTF_8).trim();
            return expected.equals(actual);
        } catch (IOException ignored) {
            return false;
        }
    }

    private static void writeStamp(File stampFile, String stamp) {
        try (FileOutputStream out = new FileOutputStream(stampFile)) {
            out.write(stamp.getBytes(StandardCharsets.UTF_8));
        } catch (IOException e) {
            Log.w(TAG, "Unable to write asset stamp: " + e.getMessage());
        }
    }

    private static boolean copyAsset(AssetManager am, String assetPath, File dst) {
        File parent = dst.getParentFile();
        if (parent != null && !parent.exists() && !parent.mkdirs() && !parent.isDirectory()) {
            Log.w(TAG, "Unable to create directory for asset " + assetPath);
            return false;
        }
        File tmp = new File(dst.getPath() + ".tmp");
        try (InputStream in = am.open(assetPath);
             FileOutputStream out = new FileOutputStream(tmp)) {
            byte[] buf = new byte[16384];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
            }
            out.getFD().sync();
            if (!tmp.renameTo(dst)) {
                dst.delete();
                if (!tmp.renameTo(dst)) {
                    tmp.delete();
                    Log.w(TAG, "Unable to install extracted asset " + assetPath);
                    return false;
                }
            }
            return true;
        } catch (IOException e) {
            tmp.delete();
            Log.w(TAG, "Unable to extract asset " + assetPath + ": " + e.getMessage());
            return false;
        }
    }

    // ---- JNI bridge methods called from native C++ adapters ----

    public static String getFilesDirPath() {
        OpenXCloudActivity act = sInstance;
        if (act == null || act.getFilesDir() == null) return ".";
        return act.getFilesDir().getAbsolutePath();
    }

    public static int getLinkHint() {
        OpenXCloudActivity act = sInstance;
        if (act == null) return 0;
        ConnectivityManager cm = (ConnectivityManager) act.getSystemService(Context.CONNECTIVITY_SERVICE);
        if (cm == null) return 0;
        if (Build.VERSION.SDK_INT >= 23) {
            Network net = cm.getActiveNetwork();
            if (net == null) return 0;
            NetworkCapabilities caps = cm.getNetworkCapabilities(net);
            if (caps == null) return 0;
            if (caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET)) return 1;
            if (caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) return 2;
            return 0;
        }
        @SuppressWarnings("deprecation")
        NetworkInfo info = cm.getActiveNetworkInfo();
        if (info == null || !info.isConnected()) return 0;
        @SuppressWarnings("deprecation")
        int type = info.getType();
        if (type == ConnectivityManager.TYPE_ETHERNET) return 1;
        if (type == ConnectivityManager.TYPE_WIFI) return 2;
        return 0;
    }

    public static boolean isWifi() {
        return getLinkHint() == 2;
    }

    public static String getLocale() {
        Locale locale = Locale.getDefault();
        if (locale == null) return "en-US";
        String tag = locale.toLanguageTag();
        return (tag == null || tag.isEmpty()) ? "en-US" : tag;
    }

    public static int getTzOffsetMinutes() {
        return TimeZone.getDefault().getOffset(System.currentTimeMillis()) / 60000;
    }

    public static boolean openUrl(String url) {
        OpenXCloudActivity act = sInstance;
        if (act == null || url == null) return false;
        if (!url.startsWith("https://") && !url.startsWith("http://")) return false;
        try {
            Intent intent = new Intent(Intent.ACTION_VIEW, Uri.parse(url));
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            act.startActivity(intent);
            return true;
        } catch (Exception e) {
            Log.w(TAG, "openUrl failed: " + e.getMessage());
            return false;
        }
    }

    public static boolean isTv() {
        OpenXCloudActivity act = sInstance;
        if (act == null) return false;
        UiModeManager uiMode = (UiModeManager) act.getSystemService(Context.UI_MODE_SERVICE);
        if (uiMode != null && uiMode.getCurrentModeType() == Configuration.UI_MODE_TYPE_TELEVISION) {
            return true;
        }
        PackageManager pm = act.getPackageManager();
        return pm != null && pm.hasSystemFeature(PackageManager.FEATURE_LEANBACK);
    }

    public static boolean hasTouchscreen() {
        OpenXCloudActivity act = sInstance;
        if (act == null) return false;
        PackageManager pm = act.getPackageManager();
        return pm != null && pm.hasSystemFeature(PackageManager.FEATURE_TOUCHSCREEN);
    }

    public static int getApiLevel() {
        return Build.VERSION.SDK_INT;
    }

    public static boolean isDebugBuild() {
        return BuildConfig.DEBUG;
    }

    public static boolean isDebugDiagnosticsRequested() {
        if (!BuildConfig.DEBUG) return false;
        OpenXCloudActivity act = sInstance;
        return act != null && act.mDebugDiagnosticsRequested;
    }

    public static void setVideoRect(final int logicalX, final int logicalY,
                                    final int logicalW, final int logicalH) {
        final OpenXCloudActivity act = sInstance;
        if (act == null) return;
        act.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (act.mVideoSurface == null || act.mLayout == null) return;
                int containerW = act.mLayout.getWidth();
                int containerH = act.mLayout.getHeight();
                if (containerW <= 0 || containerH <= 0 || logicalW <= 0 || logicalH <= 0 ||
                        (logicalX <= 0 && logicalY <= 0 && logicalW >= 1920 && logicalH >= 1080)) {
                    RelativeLayout.LayoutParams full = new RelativeLayout.LayoutParams(
                            ViewGroup.LayoutParams.MATCH_PARENT,
                            ViewGroup.LayoutParams.MATCH_PARENT);
                    act.mVideoSurface.setLayoutParams(full);
                    return;
                }

                double scaleX = (double) containerW / 1920.0;
                double scaleY = (double) containerH / 1080.0;
                double scale = Math.min(scaleX, scaleY);
                double offX = ((double) containerW - 1920.0 * scale) * 0.5;
                double offY = ((double) containerH - 1080.0 * scale) * 0.5;

                int x0 = clamp((int) Math.round(offX + logicalX * scale), 0, containerW);
                int y0 = clamp((int) Math.round(offY + logicalY * scale), 0, containerH);
                int x1 = clamp((int) Math.round(offX + (logicalX + logicalW) * scale), x0, containerW);
                int y1 = clamp((int) Math.round(offY + (logicalY + logicalH) * scale), y0, containerH);
                int w = Math.max(1, x1 - x0);
                int h = Math.max(1, y1 - y0);
                if (x0 + w > containerW) x0 = Math.max(0, containerW - w);
                if (y0 + h > containerH) y0 = Math.max(0, containerH - h);

                RelativeLayout.LayoutParams pip = new RelativeLayout.LayoutParams(w, h);
                pip.leftMargin = x0;
                pip.topMargin = y0;
                act.mVideoSurface.setLayoutParams(pip);
            }
        });
    }

    private static int clamp(int value, int lo, int hi) {
        return Math.max(lo, Math.min(hi, value));
    }

    // Isolated class so API 21-29 ART/Dalvik never loads API 30 WindowInsetsController symbols.
    private static final class Api30InsetsHelper {
        static void apply(Window window) {
            window.getDecorView();
            WindowInsetsController controller = window.getInsetsController();
            if (controller == null) return;
            controller.setSystemBarsBehavior(
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            controller.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
        }
    }

    // Isolated class so API 21-32 ART/Dalvik never loads API 33 OnBackInvokedDispatcher symbols.
    private static final class Api33BackHelper {
        static void register(OpenXCloudActivity activity) {
            activity.getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                    OnBackInvokedDispatcher.PRIORITY_DEFAULT,
                    new OnBackInvokedCallback() {
                        @Override
                        public void onBackInvoked() {
                            SDLActivity.onNativeKeyDown(KeyEvent.KEYCODE_BACK);
                            SDLActivity.onNativeKeyUp(KeyEvent.KEYCODE_BACK);
                        }
                    });
        }
    }
}
