package com.example.testapp.ui.activities;

import android.os.Bundle;
import android.text.TextUtils;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.Toast;

import androidx.annotation.Nullable;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatActivity;

import com.example.testapp.R;
import com.example.testapp.network.ApiService;
import com.example.testapp.network.RetrofitClient;
import com.example.testapp.network.dto.ChangePasswordRequest;
import com.example.testapp.network.dto.SaveSettingsRequest;
import com.example.testapp.network.dto.WifiConnectRequest;
import com.example.testapp.network.models.SettingsResponse;
import com.example.testapp.network.models.SimpleStatus;
import com.example.testapp.network.models.WifiNetwork;
import com.example.testapp.network.models.WifiConnectResponse;

import java.util.List;

import okhttp3.ResponseBody;
import retrofit2.Call;
import retrofit2.Callback;
import retrofit2.Response;

public class SettingsActivity extends AppCompatActivity {

    private EditText edtStaSsid, edtStaPass, edtApSsid, edtApPass, edtPanelPass;
    private CheckBox chkHide;
    private Button btnScan, btnConnect, btnSave, btnBack;
    private ApiService api;

    @Override
    protected void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_settings);
        api = RetrofitClient.getApiService();

        edtStaSsid = findViewById(R.id.edtStaSsid);
        edtStaPass = findViewById(R.id.edtStaPass);
        edtApSsid = findViewById(R.id.edtApSsid);
        edtApPass = findViewById(R.id.edtApPass);
        edtPanelPass = findViewById(R.id.edtPanelPass);
        chkHide = findViewById(R.id.chkHide);
        btnScan = findViewById(R.id.btnScanWifi);
        btnConnect = findViewById(R.id.btnConnectSave);
        btnSave = findViewById(R.id.btnSaveSettings);
        btnBack = findViewById(R.id.btnBackSettings);

        btnScan.setOnClickListener(v -> scanWifi());
        btnConnect.setOnClickListener(v -> connectAndSave());
        btnSave.setOnClickListener(v -> saveOnlySettings());
        btnBack.setOnClickListener(v -> finish());

        loadSettings();
    }

    private void loadSettings() {
        api.getSettings().enqueue(new Callback<SettingsResponse>() {
            @Override
            public void onResponse(Call<SettingsResponse> call, Response<SettingsResponse> response) {
                if (response.isSuccessful() && response.body() != null) {
                    SettingsResponse s = response.body();
                    edtStaSsid.setText(s.getStaSsid());
                    edtApSsid.setText(s.getApSsid());
                    edtApPass.setText(s.getApPassword());
                    chkHide.setChecked(s.isHideAp());
                }
            }

            @Override
            public void onFailure(Call<SettingsResponse> call, Throwable t) {
                Toast.makeText(SettingsActivity.this, "خطا در تنظیمات", Toast.LENGTH_SHORT).show();
            }
        });
    }

    private void scanWifi() {
        btnScan.setEnabled(false);
        api.scanWifi().enqueue(new Callback<List<WifiNetwork>>() {
            @Override
            public void onResponse(Call<List<WifiNetwork>> call, Response<List<WifiNetwork>> response) {
                btnScan.setEnabled(true);
                if (response.isSuccessful() && response.body() != null) {
                    List<WifiNetwork> list = response.body();
                    List<String> names = new java.util.ArrayList<>();
                    for (WifiNetwork n : list) {
                        names.add(n.ssid);
                    }
                    ArrayAdapter<String> adapter = new ArrayAdapter<>(SettingsActivity.this, android.R.layout.simple_list_item_1, names);
                    new AlertDialog.Builder(SettingsActivity.this)
                            .setTitle(R.string.scan_networks_full)
                            .setAdapter(adapter, (d, i) -> edtStaSsid.setText(names.get(i)))
                            .setNegativeButton(R.string.cancel, null)
                            .show();
                } else {
                    Toast.makeText(SettingsActivity.this, "خطا در جستجو", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<List<WifiNetwork>> call, Throwable t) {
                btnScan.setEnabled(true);
                Toast.makeText(SettingsActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }

    private void connectAndSave() {
        String ssid = edtStaSsid.getText().toString();
        String pass = edtStaPass.getText().toString();
        btnConnect.setEnabled(false);
        api.connectWifi(new WifiConnectRequest(ssid, pass)).enqueue(new Callback<WifiConnectResponse>() {
            @Override
            public void onResponse(Call<WifiConnectResponse> call, Response<WifiConnectResponse> response) {
                btnConnect.setEnabled(true);
                saveSettings();
            }

            @Override
            public void onFailure(Call<WifiConnectResponse> call, Throwable t) {
                btnConnect.setEnabled(true);
                Toast.makeText(SettingsActivity.this, "خطا در اتصال", Toast.LENGTH_SHORT).show();
            }
        });
    }

    private void saveOnlySettings() {
        saveSettings();
    }

    private void saveSettings() {
        SaveSettingsRequest req = new SaveSettingsRequest(
                edtStaSsid.getText().toString(),
                edtStaPass.getText().toString(),
                edtApSsid.getText().toString(),
                edtApPass.getText().toString(),
                chkHide.isChecked()
        );
        api.saveSettings(req).enqueue(new Callback<ResponseBody>() {
            @Override
            public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {
                if (response.isSuccessful()) {
                    changePanelPasswordIfNeeded();
                    Toast.makeText(SettingsActivity.this, "ذخیره شد، ممکن است دستگاه ریست شود", Toast.LENGTH_LONG).show();
                    finish();
                } else {
                    Toast.makeText(SettingsActivity.this, "خطا در ذخیره", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<ResponseBody> call, Throwable t) {
                Toast.makeText(SettingsActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }

    private void changePanelPasswordIfNeeded() {
        String newPass = edtPanelPass.getText().toString();
        if (!TextUtils.isEmpty(newPass)) {
            api.changePassword(new ChangePasswordRequest(newPass)).enqueue(new Callback<ResponseBody>() {
                @Override public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {}
                @Override public void onFailure(Call<ResponseBody> call, Throwable t) {}
            });
        }
    }
}

