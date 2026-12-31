package com.bundals.smartrestaurant;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Insets;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.webkit.CookieManager;
import android.webkit.JavascriptInterface;
import android.webkit.PermissionRequest;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.Toast;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Smart Restaurant Ecosystem — Dinezzy Android App (v2.0.0)
 *
 * Features:
 * - Auto-connects to the live Dinezzy server (customer QR menu, checkout, live tracking,
 *   issue reviews, staff login, owner/manager/kitchen/cashier/waiter admin dashboards).
 * - Runtime Android CAMERA permission + WebChromeClient.onPermissionRequest for live QR scanning.
 * - Native onShowFileChooser support so <input type="file" capture="environment"> opens the
 *   phone's camera/gallery picker for QR photo upload & dish photo uploads.
 * - Persistent CookieManager so staff login sessions stay signed in across portals & restarts.
 * - Safe POSIX-packed AssetManager offline fallback so net::ERR_FILE_NOT_FOUND can never happen.
 */
public class MainActivity extends Activity {
    private static final String PREFS_NAME = "smart_restaurant_prefs";
    private static final String KEY_SERVER_URL = "server_url";
    private static final String DEFAULT_SERVER_URL = "http://10.237.124.2:3000/";
    private static final String OFFLINE_BASE_URL = "https://local.gardentable.app/";

    private static final int REQ_FILE_CHOOSER = 1001;
    private static final int REQ_CAMERA_PERMISSION = 1002;

    private WebView webView;
    private SharedPreferences prefs;
    private ValueCallback<Uri[]> filePathCallback;
    private PermissionRequest pendingWebPermission;
    private boolean fallbackShownForAttempt = false;

    @SuppressLint("SetJavaScriptEnabled")
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.parseColor("#6B432E"));

        if (Build.VERSION.SDK_INT >= 30) {
            root.setOnApplyWindowInsetsListener((View v, WindowInsets insets) -> {
                Insets bars = insets.getInsets(WindowInsets.Type.systemBars());
                v.setPadding(bars.left, bars.top, bars.right, bars.bottom);
                return WindowInsets.CONSUMED;
            });
        } else {
            root.setFitsSystemWindows(true);
        }

        webView = new WebView(this);
        webView.setBackgroundColor(Color.parseColor("#F6F0E8"));
        webView.setOverScrollMode(View.OVER_SCROLL_IF_CONTENT_SCROLLS);

        // Persistent cookies so HttpOnly staff sessions work across portals & restarts
        CookieManager cookieManager = CookieManager.getInstance();
        cookieManager.setAcceptCookie(true);
        cookieManager.setAcceptThirdPartyCookies(webView, true);

        WebSettings settings = webView.getSettings();
        settings.setJavaScriptEnabled(true);
        settings.setDomStorageEnabled(true);
        settings.setDatabaseEnabled(true);
        settings.setAllowFileAccess(true);
        settings.setAllowContentAccess(true);
        settings.setMediaPlaybackRequiresUserGesture(false);
        settings.setUseWideViewPort(true);
        settings.setLoadWithOverviewMode(true);
        settings.setCacheMode(WebSettings.LOAD_DEFAULT);
        settings.setMixedContentMode(WebSettings.MIXED_CONTENT_COMPATIBILITY_MODE);
        settings.setBuiltInZoomControls(false);
        settings.setDisplayZoomControls(false);

        webView.addJavascriptInterface(new AndroidBridge(), "AndroidBridge");

        webView.setWebChromeClient(new WebChromeClient() {
            @Override
            public void onPermissionRequest(PermissionRequest request) {
                runOnUiThread(() -> {
                    boolean needsCamera = false;
                    for (String res : request.getResources()) {
                        if (PermissionRequest.RESOURCE_VIDEO_CAPTURE.equals(res)) {
                            needsCamera = true;
                            break;
                        }
                    }
                    if (needsCamera && checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
                        pendingWebPermission = request;
                        requestPermissions(new String[]{Manifest.permission.CAMERA}, REQ_CAMERA_PERMISSION);
                    } else {
                        request.grant(request.getResources());
                    }
                });
            }

            @Override
            public boolean onShowFileChooser(
                WebView view,
                ValueCallback<Uri[]> callback,
                FileChooserParams fileChooserParams
            ) {
                if (filePathCallback != null) {
                    filePathCallback.onReceiveValue(null);
                }
                filePathCallback = callback;

                try {
                    Intent chooser = fileChooserParams.createIntent();
                    startActivityForResult(chooser, REQ_FILE_CHOOSER);
                    return true;
                } catch (Exception e) {
                    Intent fallback = new Intent(Intent.ACTION_GET_CONTENT);
                    fallback.addCategory(Intent.CATEGORY_OPENABLE);
                    fallback.setType("image/*");
                    startActivityForResult(Intent.createChooser(fallback, "Select QR / Photo"), REQ_FILE_CHOOSER);
                    return true;
                }
            }
        });

        webView.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                Uri uri = request.getUrl();
                String scheme = uri.getScheme();
                if (scheme == null) {
                    return false;
                }
                if (scheme.equals("http") || scheme.equals("https") || scheme.equals("data")) {
                    return false;
                }
                try {
                    Intent intent = scheme.equals("intent")
                        ? Intent.parseUri(uri.toString(), Intent.URI_INTENT_SCHEME)
                        : new Intent(Intent.ACTION_VIEW, uri);
                    intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    startActivity(intent);
                    return true;
                } catch (Exception e) {
                    Toast.makeText(
                        MainActivity.this,
                        "No compatible app found for this action.",
                        Toast.LENGTH_SHORT
                    ).show();
                    return true;
                }
            }

            @Override
            public void onPageFinished(WebView view, String url) {
                super.onPageFinished(view, url);
                CookieManager.getInstance().flush();
                if (url != null && !url.startsWith(OFFLINE_BASE_URL)) {
                    fallbackShownForAttempt = false;
                }
            }

            @Override
            public void onReceivedError(
                WebView view,
                WebResourceRequest request,
                WebResourceError error
            ) {
                if (request.isForMainFrame()) {
                    String failing = request.getUrl().toString();
                    int code = error.getErrorCode();
                    boolean networkDown = code == WebViewClient.ERROR_CONNECT
                        || code == WebViewClient.ERROR_HOST_LOOKUP
                        || code == WebViewClient.ERROR_TIMEOUT
                        || code == WebViewClient.ERROR_IO
                        || code == WebViewClient.ERROR_UNKNOWN;

                    if (networkDown && !failing.startsWith(OFFLINE_BASE_URL) && !fallbackShownForAttempt) {
                        fallbackShownForAttempt = true;
                        Toast.makeText(
                            MainActivity.this,
                            "Live server unreachable — opened offline demo. Tap 'Live Server' to retry or update URL.",
                            Toast.LENGTH_LONG
                        ).show();
                        loadOfflineApp();
                    }
                }
            }
        });

        root.addView(
            webView,
            new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT,
                Gravity.CENTER
            )
        );
        setContentView(root);

        String savedUrl = prefs.getString(KEY_SERVER_URL, "");
        String initialUrl = (savedUrl != null && !savedUrl.trim().isEmpty())
            ? savedUrl.trim()
            : DEFAULT_SERVER_URL;
        fallbackShownForAttempt = false;
        webView.loadUrl(initialUrl);
    }

    @Override
    protected void onPause() {
        super.onPause();
        CookieManager.getInstance().flush();
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == REQ_CAMERA_PERMISSION && pendingWebPermission != null) {
            PermissionRequest req = pendingWebPermission;
            pendingWebPermission = null;
            List<String> granted = new ArrayList<>();
            for (String res : req.getResources()) {
                if (PermissionRequest.RESOURCE_VIDEO_CAPTURE.equals(res)) {
                    if (grantResults.length > 0 && grantResults[0] == PackageManager.PERMISSION_GRANTED) {
                        granted.add(res);
                    }
                } else {
                    granted.add(res);
                }
            }
            if (!granted.isEmpty()) {
                req.grant(granted.toArray(new String[0]));
            } else {
                req.deny();
                Toast.makeText(this, "Camera permission denied — use Upload QR Photo instead.", Toast.LENGTH_SHORT).show();
            }
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_FILE_CHOOSER && filePathCallback != null) {
            Uri[] results = null;
            if (resultCode == Activity.RESULT_OK && data != null) {
                String dataString = data.getDataString();
                if (dataString != null) {
                    results = new Uri[]{Uri.parse(dataString)};
                } else if (data.getClipData() != null) {
                    int count = data.getClipData().getItemCount();
                    results = new Uri[count];
                    for (int i = 0; i < count; i++) {
                        results[i] = data.getClipData().getItemAt(i).getUri();
                    }
                }
            }
            filePathCallback.onReceiveValue(results);
            filePathCallback = null;
        }
    }

    private void loadOfflineApp() {
        String html = readAssetText("offline/index.html");
        if (html == null || html.isEmpty()) {
            html = "<!DOCTYPE html><html><body style='font-family:sans-serif;background:#F6F0E8;color:#27231F;padding:24px'>"
                + "<h2>Dinezzy Smart Restaurant</h2>"
                + "<p>Offline asset could not be read. Tap below to connect a live server URL.</p>"
                + "<button onclick='AndroidBridge.openServerSettings()' style='background:#6B432E;color:#fff;padding:12px 18px;border:0;border-radius:10px'>Connect Server</button>"
                + "</body></html>";
        }
        webView.loadDataWithBaseURL(OFFLINE_BASE_URL, html, "text/html", "UTF-8", null);
    }

    private String readAssetText(String assetPath) {
        try (InputStream is = getAssets().open(assetPath);
             ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] buf = new byte[4096];
            int n;
            while ((n = is.read(buf)) != -1) {
                out.write(buf, 0, n);
            }
            return new String(out.toByteArray(), StandardCharsets.UTF_8);
        } catch (Exception e) {
            return null;
        }
    }

    @SuppressWarnings("deprecation")
    @Override
    public void onBackPressed() {
        if (webView != null && webView.canGoBack()) {
            webView.goBack();
        } else {
            super.onBackPressed();
        }
    }

    private void showServerDialog() {
        EditText input = new EditText(this);
        input.setHint(DEFAULT_SERVER_URL);
        String current = prefs.getString(KEY_SERVER_URL, DEFAULT_SERVER_URL);
        input.setText(current);
        int pad = (int) (20 * getResources().getDisplayMetrics().density);
        input.setPadding(pad, pad, pad, pad);

        new AlertDialog.Builder(this)
            .setTitle("Connect Live Dinezzy Server")
            .setMessage("Enter your deployed HTTPS Vercel URL or laptop Wi-Fi URL (default: " + DEFAULT_SERVER_URL + "):")
            .setView(input)
            .setPositiveButton("Connect", (dialog, which) -> {
                String raw = input.getText().toString().trim();
                String url = raw.isEmpty()
                    ? DEFAULT_SERVER_URL
                    : (raw.startsWith("http://") || raw.startsWith("https://") ? raw : "http://" + raw);
                prefs.edit().putString(KEY_SERVER_URL, url).apply();
                fallbackShownForAttempt = false;
                webView.loadUrl(url);
            })
            .setNeutralButton("Offline Demo", (dialog, which) -> loadOfflineApp())
            .setNegativeButton("Cancel", null)
            .show();
    }

    public class AndroidBridge {
        @JavascriptInterface
        public void saveAndLoadUrl(String url) {
            runOnUiThread(() -> {
                if (url == null || url.trim().isEmpty()) {
                    return;
                }
                String normalized = url.startsWith("http://") || url.startsWith("https://")
                    ? url.trim()
                    : "http://" + url.trim();
                prefs.edit().putString(KEY_SERVER_URL, normalized).apply();
                fallbackShownForAttempt = false;
                webView.loadUrl(normalized);
            });
        }

        @JavascriptInterface
        public void openServerSettings() {
            runOnUiThread(MainActivity.this::showServerDialog);
        }

        @JavascriptInterface
        public void loadOffline() {
            runOnUiThread(MainActivity.this::loadOfflineApp);
        }

        @JavascriptInterface
        public String getDefaultServerUrl() {
            return DEFAULT_SERVER_URL;
        }
    }
}
