package com.example.testapp.ui.activities;

import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.widget.TextView;
import android.widget.Toast;

import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;

import com.example.testapp.R;
import com.example.testapp.network.RetrofitClient;
import com.example.testapp.network.dto.PasswordResetRequest;
import com.example.testapp.network.models.SimpleStatus;
import com.google.android.material.button.MaterialButton;

import java.util.Map;

import okhttp3.ResponseBody;
import retrofit2.Call;
import retrofit2.Callback;
import retrofit2.Response;

public class RecoveryActivity extends AppCompatActivity {

    private MaterialButton btnStart;
    private TextView txtStatus;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private boolean polling = false;

    @Override
    protected void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_recovery);

        btnStart = findViewById(R.id.btnStartRecovery);
        txtStatus = findViewById(R.id.txtStatus);

        btnStart.setOnClickListener(v -> startRecovery());
    }

    private void startRecovery() {
        btnStart.setEnabled(false);
        txtStatus.setText(R.string.recovery_wait);
        RetrofitClient.getApiService().resetPanel(new PasswordResetRequest(null, null)).enqueue(new Callback<ResponseBody>() {
            @Override
            public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {
                if (response.isSuccessful()) {
                    startPolling();
                } else {
                    btnStart.setEnabled(true);
                    Toast.makeText(RecoveryActivity.this, "خطا در شروع", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<ResponseBody> call, Throwable t) {
                btnStart.setEnabled(true);
                Toast.makeText(RecoveryActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }

    private void startPolling() {
        polling = true;
        handler.postDelayed(this::poll, 1000);
    }

    private void poll() {
        if (!polling) return;
        RetrofitClient.getApiService().recoverStatus().enqueue(new Callback<ResponseBody>() {
            @Override
            public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {
                try {
                    if (response.isSuccessful() && response.body() != null) {
                        String json = response.body().string();
                        org.json.JSONObject obj = new org.json.JSONObject(json);
                        if (obj.optBoolean("ready", false)) {
                            String token = obj.optString("token", null);
                            if (token != null) {
                                polling = false;
                                Intent i = new Intent(RecoveryActivity.this, ResetPasswordActivity.class);
                                i.putExtra("token", token);
                                startActivity(i);
                                finish();
                                return;
                            }
                        }
                    }
                } catch (Exception ignored) {}
                handler.postDelayed(RecoveryActivity.this::poll, 1000);
            }

            @Override
            public void onFailure(Call<ResponseBody> call, Throwable t) {
                handler.postDelayed(RecoveryActivity.this::poll, 1000);
            }
        });
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        polling = false;
    }
}
