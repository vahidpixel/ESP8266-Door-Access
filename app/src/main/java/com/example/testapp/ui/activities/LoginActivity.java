package com.example.testapp.ui.activities;

import android.content.Intent;
import android.os.Bundle;
import android.text.Editable;
import android.text.TextWatcher;
import android.view.View;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.Toast;

import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;

import com.example.testapp.R;
import com.example.testapp.data.SessionManager;
import com.example.testapp.network.ApiService;
import com.example.testapp.network.RetrofitClient;
import com.example.testapp.network.dto.LoginRequest;
import com.google.android.material.button.MaterialButton;

import okhttp3.Headers;
import retrofit2.Call;
import retrofit2.Callback;
import retrofit2.Response;

public class LoginActivity extends AppCompatActivity {

    private EditText edtUser;
    private EditText edtPass;
    private MaterialButton btnLogin;
    private ImageView toggle;

    @Override
    protected void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_login);

        edtUser = findViewById(R.id.edtUser);
        edtPass = findViewById(R.id.edtPass);
        btnLogin = findViewById(R.id.btnLogin);
        toggle = findViewById(R.id.togglePass);

        TextWatcher watcher = new SimpleWatcher();
        edtUser.addTextChangedListener(watcher);
        edtPass.addTextChangedListener(watcher);

        toggle.setOnClickListener(v -> togglePassword());
        btnLogin.setOnClickListener(v -> doLogin());
        findViewById(R.id.btnRecover).setOnClickListener(v -> startActivity(new Intent(this, RecoveryActivity.class)));

        updateButtonState();
    }

    private void togglePassword() {
        boolean visible = edtPass.getInputType() == (android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD);
        edtPass.setInputType(visible ?
                (android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD) :
                (android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD));
        edtPass.setSelection(edtPass.getText().length());
    }

    private void updateButtonState() {
        btnLogin.setEnabled(edtUser.length() > 0 && edtPass.length() >= 4);
    }

    private void doLogin() {
        btnLogin.setEnabled(false);
        ApiService api = RetrofitClient.getApiService();
        api.login(new LoginRequest(edtUser.getText().toString(), edtPass.getText().toString())).enqueue(new Callback<okhttp3.ResponseBody>() {
            @Override
            public void onResponse(Call<okhttp3.ResponseBody> call, Response<okhttp3.ResponseBody> response) {
                btnLogin.setEnabled(true);
                if (!response.isSuccessful()) {
                    Toast.makeText(LoginActivity.this, "خطا در ارتباط با دستگاه", Toast.LENGTH_SHORT).show();
                    return;
                }
                String body = null;
                try {
                    body = response.body() != null ? response.body().string().trim() : "";
                } catch (Exception ignored) { }
                String token = extractToken(response.headers());
                if ("OK".equalsIgnoreCase(body) && token != null && !token.isEmpty()) {
                    SessionManager.get().saveToken(token);
                    validateSession();
                } else if ("FAIL".equalsIgnoreCase(body)) {
                    Toast.makeText(LoginActivity.this, "نام کاربری یا رمز عبور اشتباه است", Toast.LENGTH_SHORT).show();
                } else {
                    Toast.makeText(LoginActivity.this, "خطا در ارتباط با دستگاه", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<okhttp3.ResponseBody> call, Throwable t) {
                btnLogin.setEnabled(true);
                Toast.makeText(LoginActivity.this, "خطا در ارتباط با دستگاه", Toast.LENGTH_SHORT).show();
                startActivity(new Intent(LoginActivity.this, NotConnectedActivity.class));
                finish();
            }
        });
    }

    private void validateSession() {
        RetrofitClient.getApiService().validateSession().enqueue(new Callback<ResponseBody>() {
            @Override
            public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {
                if (response.isSuccessful()) {
                    startActivity(new Intent(LoginActivity.this, MainDashboardActivity.class));
                    finish();
                } else {
                    SessionManager.get().clear();
                    Toast.makeText(LoginActivity.this, "اعتبارسنجی شکست خورد", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<ResponseBody> call, Throwable t) {
                Toast.makeText(LoginActivity.this, "خطا در ارتباط با دستگاه", Toast.LENGTH_SHORT).show();
                startActivity(new Intent(LoginActivity.this, NotConnectedActivity.class));
                finish();
            }
        });
    }

    private String extractToken(Headers headers) {
        String headerToken = headers.get("X-Session");
        if (headerToken != null) return headerToken;
        String cookie = headers.get("Set-Cookie");
        if (cookie != null) {
            for (String part : cookie.split(";")) {
                if (part.trim().startsWith("session=")) {
                    return part.trim().substring("session=".length());
                }
            }
        }
        return null;
    }

    private class SimpleWatcher implements TextWatcher {
        @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
        @Override public void onTextChanged(CharSequence s, int start, int before, int count) { updateButtonState(); }
        @Override public void afterTextChanged(Editable s) { updateButtonState(); }
    }
}

