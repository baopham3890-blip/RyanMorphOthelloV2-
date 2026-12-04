package com.ryanmorph.othello;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.graphics.Color;
import android.os.Bundle;
import android.webkit.JavascriptInterface;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicInteger;

public class MainActivity extends Activity {
    private WebView webView;
    private final ExecutorService engineExecutor = Executors.newSingleThreadExecutor();
    private final AtomicInteger latestReqId = new AtomicInteger(0);

    @SuppressLint("SetJavaScriptEnabled")
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        webView = new WebView(this);
        webView.setBackgroundColor(Color.parseColor("#06140f"));
        WebSettings ws = webView.getSettings();
        ws.setJavaScriptEnabled(true);
        ws.setDomStorageEnabled(true);
        ws.setAllowFileAccess(true);
        ws.setAllowContentAccess(true);
        ws.setBuiltInZoomControls(false);
        ws.setDisplayZoomControls(false);

        webView.setWebChromeClient(new WebChromeClient());
        webView.setWebViewClient(new WebViewClient());
        webView.addJavascriptInterface(new AndroidNativeBridge(), "AndroidNativeOthello");

        setContentView(webView);
        webView.loadUrl("file:///android_asset/ryan-morph-othello-ai-v2.html");
    }

    @Override
    public void onBackPressed() {
        if (webView != null && webView.canGoBack()) {
            webView.goBack();
        } else {
            super.onBackPressed();
        }
    }

    @Override
    protected void onDestroy() {
        NativeEngine.nativeCancel();
        engineExecutor.shutdownNow();
        if (webView != null) {
            webView.destroy();
        }
        super.onDestroy();
    }

    private class AndroidNativeBridge {
        @JavascriptInterface
        public String analyzeSync(String blackHex, String whiteHex, int turn, int varId, int mode, String histJson) {
            return NativeEngine.nativeAnalyze(blackHex, whiteHex, turn, varId, mode);
        }

        @JavascriptInterface
        public void analyzeAsync(int reqId, String blackHex, String whiteHex, int turn, int varId, int mode, String histJson) {
            latestReqId.set(reqId);
            NativeEngine.nativeCancel();
            engineExecutor.execute(() -> {
                if (reqId != latestReqId.get()) return;
                final String json = NativeEngine.nativeAnalyze(blackHex, whiteHex, turn, varId, mode);
                if (reqId != latestReqId.get()) return;
                if (webView != null) {
                    webView.post(() -> {
                        if (reqId == latestReqId.get() && webView != null) {
                            webView.evaluateJavascript("window.__onNativeResult(" + reqId + "," + json + ")", null);
                        }
                    });
                }
            });
        }

        @JavascriptInterface
        public void cancelSearch() {
            latestReqId.incrementAndGet();
            NativeEngine.nativeCancel();
        }

        @JavascriptInterface
        public void clearCache() {
            NativeEngine.nativeClearTT();
        }

        @JavascriptInterface
        public void setNnWeights(String payload, int mix) {
            // Pattern weights are embedded natively in C++
        }
    }
}
