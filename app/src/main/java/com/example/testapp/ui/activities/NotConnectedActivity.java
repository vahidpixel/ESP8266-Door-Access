package com.example.testapp.ui.activities;

import android.content.Intent;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkRequest;
import android.os.Bundle;
import android.provider.Settings;
import android.view.View;
import android.widget.TextView;

import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;

import com.example.testapp.R;

public class NotConnectedActivity extends AppCompatActivity {

    private ConnectivityManager connectivityManager;
    private ConnectivityManager.NetworkCallback networkCallback;
    private View chip;

    @Override
    protected void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_not_connected);

        chip = findViewById(R.id.chipStatus);
        findViewById(R.id.btnWifiSettings).setOnClickListener(v -> openWifiSettings());
        findViewById(R.id.btnRetry).setOnClickListener(v -> retry());

        connectivityManager = (ConnectivityManager) getSystemService(CONNECTIVITY_SERVICE);
        registerNetworkListener();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (connectivityManager != null && networkCallback != null) {
            connectivityManager.unregisterNetworkCallback(networkCallback);
        }
    }

    private void openWifiSettings() {
        startActivity(new Intent(Settings.ACTION_WIFI_SETTINGS));
    }

    private void retry() {
        startActivity(new Intent(this, SplashActivity.class));
        finish();
    }

    private void registerNetworkListener() {
        NetworkRequest request = new NetworkRequest.Builder()
                .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
                .build();
        networkCallback = new ConnectivityManager.NetworkCallback() {
            @Override
            public void onAvailable(Network network) {
                runOnUiThread(() -> chip.setVisibility(View.VISIBLE));
            }

            @Override
            public void onLost(Network network) {
                runOnUiThread(() -> chip.setVisibility(View.INVISIBLE));
            }
        };
        connectivityManager.registerNetworkCallback(request, networkCallback);
    }
}

