package com.example.testapp.ui.activities;

import android.content.Intent;
import android.os.Bundle;
import android.text.Editable;
import android.text.TextWatcher;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.Toast;

import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;

import com.example.testapp.R;
import com.example.testapp.network.RetrofitClient;
import com.example.testapp.network.dto.PasswordResetRequest;
import com.example.testapp.network.models.SimpleStatus;
import com.google.android.material.button.MaterialButton;

import okhttp3.ResponseBody;
import retrofit2.Call;
import retrofit2.Callback;
import retrofit2.Response;

public class ResetPasswordActivity extends AppCompatActivity {

    private EditText edtPass1, edtPass2;
    private ImageView toggle1, toggle2;
    private MaterialButton btnConfirm;
    private String token;

    @Override
    protected void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_reset_password);
        token = getIntent().getStringExtra("token");

        edtPass1 = findViewById(R.id.edtPass1Reset);
        edtPass2 = findViewById(R.id.edtPass2Reset);
        toggle1 = findViewById(R.id.togglePass1Reset);
        toggle2 = findViewById(R.id.togglePass2Reset);
        btnConfirm = findViewById(R.id.btnConfirmReset);

        TextWatcher watcher = new SimpleWatcher();
        edtPass1.addTextChangedListener(watcher);
        edtPass2.addTextChangedListener(watcher);

        toggle1.setOnClickListener(v -> toggle(edtPass1));
        toggle2.setOnClickListener(v -> toggle(edtPass2));
        btnConfirm.setOnClickListener(v -> submit());
        update();
    }

    private void toggle(EditText editText) {
        boolean visible = editText.getInputType() == (android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD);
        editText.setInputType(visible ?
                (android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD) :
                (android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD));
        editText.setSelection(editText.getText().length());
    }

    private void update() {
        boolean ok = edtPass1.length() >= 4 && edtPass1.getText().toString().equals(edtPass2.getText().toString());
        btnConfirm.setEnabled(ok);
    }

    private void submit() {
        RetrofitClient.getApiService().resetPanel(new PasswordResetRequest(token, edtPass1.getText().toString()))
                .enqueue(new Callback<ResponseBody>() {
                    @Override
                    public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {
                        if (response.isSuccessful()) {
                            Toast.makeText(ResetPasswordActivity.this, "تنظیم شد", Toast.LENGTH_SHORT).show();
                            startActivity(new Intent(ResetPasswordActivity.this, LoginActivity.class));
                            finish();
                        } else {
                            Toast.makeText(ResetPasswordActivity.this, "خطا در تنظیم", Toast.LENGTH_SHORT).show();
                        }
                    }

                    @Override
                    public void onFailure(Call<ResponseBody> call, Throwable t) {
                        Toast.makeText(ResetPasswordActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
                    }
                });
    }

    private class SimpleWatcher implements TextWatcher {
        @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
        @Override public void onTextChanged(CharSequence s, int start, int before, int count) { update(); }
        @Override public void afterTextChanged(Editable s) { update(); }
    }
}

