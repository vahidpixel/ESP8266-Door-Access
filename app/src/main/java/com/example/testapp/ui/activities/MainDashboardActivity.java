package com.example.testapp.ui.activities;

import android.content.Intent;
import android.os.Bundle;
import android.os.CountDownTimer;
import android.widget.EditText;
import android.widget.Toast;

import androidx.annotation.Nullable;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatActivity;
import androidx.recyclerview.widget.GridLayoutManager;
import androidx.recyclerview.widget.RecyclerView;

import com.example.testapp.R;
import com.example.testapp.data.SessionManager;
import com.example.testapp.network.ApiService;
import com.example.testapp.network.RetrofitClient;
import com.example.testapp.network.dto.AddCardRequest;
import com.example.testapp.network.dto.VacationModeRequest;
import com.example.testapp.network.models.SimpleStatus;
import com.example.testapp.network.models.VacationResponse;
import com.example.testapp.ui.adapters.MenuAdapter;
import com.example.testapp.ui.models.MenuItemModel;
import com.google.android.material.button.MaterialButton;

import java.util.ArrayList;
import java.util.List;

import okhttp3.ResponseBody;
import retrofit2.Call;
import retrofit2.Callback;
import retrofit2.Response;

public class MainDashboardActivity extends AppCompatActivity implements MenuAdapter.OnMenuClickListener {

    private MaterialButton btnLogout;
    private MaterialButton btnOpen;
    private RecyclerView rvMenu;

    @Override
    protected void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);

        btnLogout = findViewById(R.id.btnLogout);
        btnOpen = findViewById(R.id.btnOpenDoor);
        rvMenu = findViewById(R.id.rvMenu);

        rvMenu.setLayoutManager(new GridLayoutManager(this, 2));
        rvMenu.setAdapter(new MenuAdapter(buildMenu(), this));

        btnLogout.setOnClickListener(v -> {
            SessionManager.get().clear();
            startActivity(new Intent(this, LoginActivity.class));
            finish();
        });

        btnOpen.setOnClickListener(v -> sendUnlock());
    }

    private List<MenuItemModel> buildMenu() {
        List<MenuItemModel> list = new ArrayList<>();
        list.add(new MenuItemModel(getString(R.string.menu_cards), R.drawable.ic_cards));
        list.add(new MenuItemModel(getString(R.string.menu_add_card), R.drawable.ic_add));
        list.add(new MenuItemModel(getString(R.string.menu_unlock), R.drawable.ic_door));
        list.add(new MenuItemModel(getString(R.string.menu_remotes), R.drawable.ic_remote));
        list.add(new MenuItemModel(getString(R.string.menu_vacation), R.drawable.ic_vacation));
        list.add(new MenuItemModel(getString(R.string.menu_reports), R.drawable.ic_report));
        list.add(new MenuItemModel(getString(R.string.menu_about), R.drawable.ic_info));
        list.add(new MenuItemModel(getString(R.string.menu_settings), R.drawable.ic_settings));
        return list;
    }

    private void sendUnlock() {
        ApiService api = RetrofitClient.getApiService();
        btnOpen.setEnabled(false);
        api.unlockDoor().enqueue(new Callback<ResponseBody>() {
            @Override
            public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {
                btnOpen.setEnabled(true);
                if (response.isSuccessful()) {
                    Toast.makeText(MainDashboardActivity.this, "فرمان ارسال شد", Toast.LENGTH_SHORT).show();
                } else {
                    Toast.makeText(MainDashboardActivity.this, "خطا در ارسال", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<ResponseBody> call, Throwable t) {
                btnOpen.setEnabled(true);
                Toast.makeText(MainDashboardActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }

    @Override
    public void onMenuClick(int position) {
        switch (position) {
            case 0:
                startActivity(new Intent(this, CardsActivity.class));
                break;
            case 1:
                showAddCardDialog();
                break;
            case 2:
                sendUnlock();
                break;
            case 3:
                startActivity(new Intent(this, RemotesActivity.class));
                break;
            case 4:
                toggleVacation();
                break;
            case 5:
                startActivity(new Intent(this, ReportsActivity.class));
                break;
            case 6:
                startActivity(new Intent(this, AboutActivity.class));
                break;
            case 7:
                startActivity(new Intent(this, SettingsActivity.class));
                break;
            default:
                Toast.makeText(this, "به زودی", Toast.LENGTH_SHORT).show();
        }
    }

    private void toggleVacation() {
        ApiService api = RetrofitClient.getApiService();
        api.toggleVacation().enqueue(new Callback<VacationResponse>() {
            @Override
            public void onResponse(Call<VacationResponse> call, Response<VacationResponse> response) {
                if (response.isSuccessful() && response.body() != null) {
                    boolean val = response.body().vacation;
                    if (val) {
                        Toast.makeText(MainDashboardActivity.this, getString(R.string.dash_vacation_on), Toast.LENGTH_SHORT).show();
                    } else {
                        Toast.makeText(MainDashboardActivity.this, getString(R.string.dash_vacation_off), Toast.LENGTH_SHORT).show();
                    }
                } else {
                    Toast.makeText(MainDashboardActivity.this, "خطا در حالت سفر", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<VacationResponse> call, Throwable t) {
                Toast.makeText(MainDashboardActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }

    private void showAddCardDialog() {
        String[] options = {getString(R.string.master_card_option), getString(R.string.normal_card_option)};
        new AlertDialog.Builder(this)
                .setTitle(R.string.add_card)
                .setItems(options, (dialog, which) -> {
                    if (which == 0) {
                        startMasterCardFlow();
                    } else {
                        startNormalCardFlow();
                    }
                }).show();
    }

    private void startMasterCardFlow() {
        ApiService api = RetrofitClient.getApiService();
        api.startMasterCard().enqueue(new Callback<SimpleStatus>() {
            @Override
            public void onResponse(Call<SimpleStatus> call, Response<SimpleStatus> response) {
                if (response.isSuccessful()) {
                    showCountdownDialog(getString(R.string.master_card_msg), true);
                } else {
                    Toast.makeText(MainDashboardActivity.this, "خطا در شروع کارت مادر", Toast.LENGTH_SHORT).show();
                }
            }

            @Override
            public void onFailure(Call<SimpleStatus> call, Throwable t) {
                Toast.makeText(MainDashboardActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
            }
        });
    }

    private void startNormalCardFlow() {
        EditText input = new EditText(this);
        input.setHint(R.string.card_name_hint);
        input.setTextDirection(android.view.View.TEXT_DIRECTION_RTL);
        new AlertDialog.Builder(this)
                .setTitle(R.string.normal_card_option)
                .setView(input)
                .setPositiveButton(R.string.start, (d, w) -> {
                    String name = input.getText().toString().trim();
                    if (name.isEmpty()) {
                        Toast.makeText(this, "نام را وارد کنید", Toast.LENGTH_SHORT).show();
                        return;
                    }
                    RetrofitClient.getApiService().startAddCard(new AddCardRequest(name)).enqueue(new Callback<SimpleStatus>() {
                        @Override
                        public void onResponse(Call<SimpleStatus> call, Response<SimpleStatus> response) {
                            if (response.isSuccessful()) {
                                showCountdownDialog("در حال افزودن کارت...", false);
                            } else {
                                Toast.makeText(MainDashboardActivity.this, "خطا در افزودن کارت", Toast.LENGTH_SHORT).show();
                            }
                        }

                        @Override
                        public void onFailure(Call<SimpleStatus> call, Throwable t) {
                            Toast.makeText(MainDashboardActivity.this, "خطا در ارتباط", Toast.LENGTH_SHORT).show();
                        }
                    });
                })
                .setNegativeButton(R.string.cancel, null)
                .show();
    }

    private void showCountdownDialog(String message, boolean master) {
        AlertDialog dialog = new AlertDialog.Builder(this)
                .setCancelable(false)
                .setTitle(message)
                .setMessage("30s")
                .setPositiveButton(R.string.cancel, (d, w) -> {
                    if (master) {
                        RetrofitClient.getApiService().cancelMasterCard().enqueue(emptyCallback());
                    } else {
                        RetrofitClient.getApiService().cancelAddCard().enqueue(emptyCallback());
                    }
                })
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
                startActivity(new Intent(MainDashboardActivity.this, CardsActivity.class));
            }
        };
        dialog.setOnDismissListener(d -> timer.cancel());
        timer.start();
    }

    private Callback<ResponseBody> emptyCallback() {
        return new Callback<ResponseBody>() {
            @Override public void onResponse(Call<ResponseBody> call, Response<ResponseBody> response) {}
            @Override public void onFailure(Call<ResponseBody> call, Throwable t) {}
        };
    }
}
