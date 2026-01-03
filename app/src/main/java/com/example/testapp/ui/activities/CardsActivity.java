package com.example.testapp.ui.activities;

import android.os.Bundle;
import android.widget.Toast;

import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;

import com.example.testapp.R;
import com.example.testapp.network.ApiService;
import com.example.testapp.network.RetrofitClient;
import com.example.testapp.network.dto.CardDeleteRequest;
import com.example.testapp.network.models.CardItem;
import com.example.testapp.network.models.SimpleStatus;
import com.example.testapp.ui.adapters.CardsAdapter;

import java.util.ArrayList;
import java.util.List;

import okhttp3.ResponseBody;
import retrofit2.Call;
import retrofit2.Callback;
import retrofit2.Response;

public class CardsActivity extends AppCompatActivity implements CardsAdapter.OnCardDeleteListener {

    private RecyclerView rv;
    private CardsAdapter adapter;

    @Override
    protected void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_cards);

        rv = findViewById(R.id.rvCards);
        rv.setLayoutManager(new LinearLayoutManager(this));
        adapter = new CardsAdapter(new ArrayList<>(), this);
        rv.setAdapter(adapter);
        loadCards();
    }

    private void loadCards() {
        RetrofitClient.getApiService().getCards().enqueue(new Callback<List<CardItem>>() {
            @Override
            public void onResponse(Call<List<CardItem>> call, Response<List<CardItem>> response) {
                if (response.isSuccessful() && response.body() != null) {
                    adapter.update(response.body());
                } else {
                    Toast.makeText(CardsActivity.this, "خطا در دریافت کارت‌ها", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<List<CardItem>> call, Throwable t) {
                Toast.makeText(CardsActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }

    @Override
    public void onDelete(CardItem item) {
        if (item.isMaster()) {
            Toast.makeText(this, "کارت مستر حذف نمی‌شود", Toast.LENGTH_SHORT).show();
            return;
        }
        RetrofitClient.getApiService().deleteCard(new CardDeleteRequest(item.getIndex())).enqueue(new Callback<ResponseBody>() {
            @Override
            public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {
                Toast.makeText(CardsActivity.this, "حذف شد", Toast.LENGTH_SHORT).show();
                loadCards();
            }

            @Override
            public void onFailure(Call<ResponseBody> call, Throwable t) {
                Toast.makeText(CardsActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }
}
