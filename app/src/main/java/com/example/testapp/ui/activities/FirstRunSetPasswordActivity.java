package com.example.testapp.ui.activities;

import android.content.Intent;
import android.os.Bundle;
import android.text.Editable;
import android.text.TextWatcher;
import android.view.View;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.TextView;
import android.widget.Toast;

import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;

import com.example.testapp.R;
import com.example.testapp.network.ApiService;
import com.example.testapp.network.RetrofitClient;
import com.example.testapp.network.dto.ChangePasswordRequest;
import com.google.android.material.button.MaterialButton;

import retrofit2.Call;
import retrofit2.Callback;
import retrofit2.Response;

public class FirstRunSetPasswordActivity extends AppCompatActivity {

    private EditText edtPass1;
    private EditText edtPass2;
    private TextView txtValidation;
    private MaterialButton btnSubmit;
    private ImageView toggle1;
    private ImageView toggle2;

    @Override
    protected void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_first_run_password);

        edtPass1 = findViewById(R.id.edtPass1);
        edtPass2 = findViewById(R.id.edtPass2);
        txtValidation = findViewById(R.id.txtValidation);
        btnSubmit = findViewById(R.id.btnSetPassword);
        toggle1 = findViewById(R.id.togglePass1);
        toggle2 = findViewById(R.id.togglePass2);

        TextWatcher watcher = new TextWatcher() {
            @Override
            public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override
            public void onTextChanged(CharSequence s, int start, int before, int count) { validate(); }
            @Override
            public void afterTextChanged(Editable s) { validate(); }
        };
        edtPass1.addTextChangedListener(watcher);
        edtPass2.addTextChangedListener(watcher);

        View.OnClickListener toggle = v -> {
            EditText target = v.getId() == R.id.togglePass1 ? edtPass1 : edtPass2;
            boolean isVisible = target.getInputType() == (android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD);
            target.setInputType(isVisible ?
                    (android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD) :
                    (android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD));
            target.setSelection(target.getText().length());
        };
        toggle1.setOnClickListener(toggle);
        toggle2.setOnClickListener(toggle);

        btnSubmit.setOnClickListener(v -> submit());
        validate();
    }

    private void validate() {
        String p1 = edtPass1.getText().toString();
        String p2 = edtPass2.getText().toString();
        boolean valid = p1.length() >= 4 && p1.equals(p2);
        txtValidation.setText(valid ? "رمز عبور معتبر است" : getString(R.string.password_rules));
        btnSubmit.setEnabled(valid);
    }

    private void submit() {
        String p1 = edtPass1.getText().toString();
        ApiService api = RetrofitClient.getApiService();
        btnSubmit.setEnabled(false);
        api.changePassword(new ChangePasswordRequest(p1)).enqueue(new Callback<com.example.testapp.network.models.SimpleStatus>() {
            @Override
            public void onResponse(Call<com.example.testapp.network.models.SimpleStatus> call, Response<com.example.testapp.network.models.SimpleStatus> response) {
                btnSubmit.setEnabled(true);
                if (response.isSuccessful()) {
                    Toast.makeText(FirstRunSetPasswordActivity.this, "رمز با موفقیت تنظیم شد", Toast.LENGTH_SHORT).show();
                    startActivity(new Intent(FirstRunSetPasswordActivity.this, LoginActivity.class));
                    finish();
                } else {
                    Toast.makeText(FirstRunSetPasswordActivity.this, "خطا در تنظیم", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<com.example.testapp.network.models.SimpleStatus> call, Throwable t) {
                btnSubmit.setEnabled(true);
                Toast.makeText(FirstRunSetPasswordActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }
}

