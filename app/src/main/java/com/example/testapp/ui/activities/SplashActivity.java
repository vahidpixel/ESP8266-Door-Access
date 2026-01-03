package com.example.testapp.ui.activities;

import android.content.Intent;
import android.net.wifi.WifiInfo;
import android.net.wifi.WifiManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.widget.Toast;

import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;

import com.example.testapp.network.ApiService;
import com.example.testapp.network.RetrofitClient;
import com.example.testapp.data.SessionManager;

import java.util.Map;

import okhttp3.ResponseBody;
import retrofit2.Call;
import retrofit2.Callback;
import retrofit2.Response;

import static android.content.Context.WIFI_SERVICE;

public class SplashActivity extends AppCompatActivity {

    private final Handler handler = new Handler(Looper.getMainLooper());

    @Override
    protected void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        // ensure session manager initialized (App also does it; keep safe)
        SessionManager.init(getApplicationContext());
        if (!isOnDoorWifi()) {
            startActivity(new Intent(this, NotConnectedActivity.class));
            finish();
            return;
        }
        checkConnectivityAndRoute();
    }

    private boolean isOnDoorWifi() {
        WifiManager wifiManager = (WifiManager) getApplicationContext().getSystemService(WIFI_SERVICE);
        if (wifiManager == null) return false;
        WifiInfo info = wifiManager.getConnectionInfo();
        if (info == null) return false;
        String ssid = info.getSSID();
        if (ssid == null) return false;
        ssid = ssid.replace("\"", "");
        return ssid.startsWith("DOOR");
    }

    private void checkConnectivityAndRoute() {
        ApiService api = RetrofitClient.getApiService();
        api.validateSession().enqueue(new Callback<ResponseBody>() {
            @Override
            public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {
                checkFirstLogin();
            }

            @Override
            public void onFailure(Call<ResponseBody> call, Throwable t) {
                startActivity(new Intent(SplashActivity.this, NotConnectedActivity.class));
                finish();
            }
        });
    }

    private void checkFirstLogin() {
        ApiService api = RetrofitClient.getApiService();
        api.checkFirstLogin().enqueue(new Callback<com.example.testapp.network.models.FirstLoginResponse>() {
            @Override
            public void onResponse(Call<com.example.testapp.network.models.FirstLoginResponse> call, Response<com.example.testapp.network.models.FirstLoginResponse> response) {
                boolean first = false;
                if (response.isSuccessful() && response.body() != null) {
                    first = response.body().isFirstLogin();
                }
                if (first) {
                    goToFirstRun();
                } else {
                    goToLogin();
                }
            }

            @Override
            public void onFailure(Call<com.example.testapp.network.models.FirstLoginResponse> call, Throwable t) {
                startActivity(new Intent(SplashActivity.this, NotConnectedActivity.class));
                finish();
            }
        });
    }

    private void goToFirstRun() {
        startActivity(new Intent(this, FirstRunSetPasswordActivity.class));
        finish();
    }

    private void goToLogin() {
        if (SessionManager.get().hasToken()) {
            validateSession();
        } else {
            startActivity(new Intent(this, LoginActivity.class));
            finish();
        }
    }

    private void validateSession() {
        ApiService api = RetrofitClient.getApiService();
        api.validateSession().enqueue(new Callback<ResponseBody>() {
            @Override
            public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {
                if (response.isSuccessful()) {
                    startActivity(new Intent(SplashActivity.this, MainDashboardActivity.class));
                } else {
                    SessionManager.get().clear();
                    startActivity(new Intent(SplashActivity.this, LoginActivity.class));
                }
                finish();
            }

            @Override
            public void onFailure(Call<ResponseBody> call, Throwable t) {
                SessionManager.get().clear();
                startActivity(new Intent(SplashActivity.this, LoginActivity.class));
                finish();
            }
        });
    }
}
