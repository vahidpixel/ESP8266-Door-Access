package com.example.testapp.ui.activities;

import android.os.Bundle;
import android.os.CountDownTimer;
import android.widget.Toast;

import androidx.annotation.Nullable;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatActivity;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;

import com.example.testapp.R;
import com.example.testapp.network.RetrofitClient;
import com.example.testapp.network.dto.CardDeleteRequest;
import com.example.testapp.network.models.RemoteItem;
import com.example.testapp.network.models.SimpleStatus;
import com.example.testapp.ui.adapters.RemotesAdapter;
import com.google.android.material.button.MaterialButton;

import java.util.ArrayList;
import java.util.List;

import okhttp3.ResponseBody;
import retrofit2.Call;
import retrofit2.Callback;
import retrofit2.Response;

public class RemotesActivity extends AppCompatActivity implements RemotesAdapter.OnRemoteDeleteListener {

    private RecyclerView rv;
    private RemotesAdapter adapter;
    private MaterialButton btnAdd;

    @Override
    protected void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_remotes);

        rv = findViewById(R.id.rvRemotes);
        btnAdd = findViewById(R.id.btnAddRemote);
        rv.setLayoutManager(new LinearLayoutManager(this));
        adapter = new RemotesAdapter(new ArrayList<>(), this);
        rv.setAdapter(adapter);

        btnAdd.setOnClickListener(v -> startLearnRemote());
        loadRemotes();
    }

    private void loadRemotes() {
        RetrofitClient.getApiService().getRemotes().enqueue(new Callback<List<RemoteItem>>() {
            @Override
            public void onResponse(Call<List<RemoteItem>> call, Response<List<RemoteItem>> response) {
                if (response.isSuccessful() && response.body() != null) {
                    adapter.update(response.body());
                } else {
                    Toast.makeText(RemotesActivity.this, "خطا در دریافت ریموت‌ها", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<List<RemoteItem>> call, Throwable t) {
                Toast.makeText(RemotesActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }

    private void startLearnRemote() {
        RetrofitClient.getApiService().startRemoteLearn().enqueue(new Callback<ResponseBody>() {
            @Override
            public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {
                if (response.isSuccessful()) {
                    showRemoteCountdown();
                } else {
                    Toast.makeText(RemotesActivity.this, "خطا در شروع یادگیری", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<ResponseBody> call, Throwable t) {
                Toast.makeText(RemotesActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }

    private void showRemoteCountdown() {
        AlertDialog dialog = new AlertDialog.Builder(this)
                .setTitle(getString(R.string.learning_remote))
                .setMessage("30s")
                .setCancelable(false)
                .setPositiveButton(R.string.cancel, (d, w) -> RetrofitClient.getApiService().cancelRemoteLearn().enqueue(empty()))
                .create();
        dialog.show();
        CountDownTimer timer = new CountDownTimer(30000, 1000) {
            @Override
            public void onTick(long millisUntilFinished) {
                dialog.setMessage((millisUntilFinished / 1000) + "s");
            }

            @Override
            public void onFinish() {
                dialog.dismiss();
                loadRemotes();
            }
        };
        dialog.setOnDismissListener(d -> timer.cancel());
        timer.start();
    }

    private Callback<ResponseBody> empty() {
        return new Callback<ResponseBody>() {
            @Override public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) { loadRemotes(); }
            @Override public void onFailure(Call<ResponseBody> call, Throwable t) { loadRemotes(); }
        };
    }

    @Override
    public void onDelete(RemoteItem item) {
        RetrofitClient.getApiService().deleteRemote(new CardDeleteRequest(item.getIndex())).enqueue(new Callback<ResponseBody>() {
            @Override
            public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {
                Toast.makeText(RemotesActivity.this, "حذف شد", Toast.LENGTH_SHORT).show();
                loadRemotes();
            }

            @Override
            public void onFailure(Call<ResponseBody> call, Throwable t) {
                Toast.makeText(RemotesActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }
}

