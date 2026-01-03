package com.example.testapp.network;

import com.example.testapp.network.dto.AddCardRequest;
import com.example.testapp.network.dto.CardDeleteRequest;
import com.example.testapp.network.dto.ChangePasswordRequest;
import com.example.testapp.network.dto.LoginRequest;
import com.example.testapp.network.dto.PasswordResetRequest;
import com.example.testapp.network.dto.SaveSettingsRequest;
import com.example.testapp.network.dto.VacationModeRequest;
import com.example.testapp.network.dto.WifiConnectRequest;
import com.example.testapp.network.models.CardItem;
import com.example.testapp.network.models.LogItem;
import com.example.testapp.network.models.RemoteItem;
import com.example.testapp.network.models.SettingsResponse;
import com.example.testapp.network.models.SimpleStatus;
import com.example.testapp.network.models.WifiNetwork;
import com.example.testapp.network.models.WifiConnectResponse;
import com.example.testapp.network.models.WifiStatusResponse;

import java.util.List;

import okhttp3.ResponseBody;
import retrofit2.Call;
import retrofit2.http.Body;
import retrofit2.http.GET;
import retrofit2.http.POST;

public interface ApiService {

    @POST("login")
    Call<ResponseBody> login(@Body LoginRequest request);

    @GET("api/session")
    Call<ResponseBody> validateSession();

    @GET("api/panel/check_first_login")
    Call<com.example.testapp.network.models.FirstLoginResponse> checkFirstLogin();

    @POST("api/panel/change_password")
    Call<ResponseBody> changePassword(@Body ChangePasswordRequest request);

    @POST("api/panel/reset")
    Call<ResponseBody> resetPanel(@Body PasswordResetRequest request);

    @GET("api/panel/recover_status")
    Call<ResponseBody> recoverStatus();

    // Cards
    @GET("api/cards")
    Call<List<CardItem>> getCards();

    @POST("api/cards/delete")
    Call<ResponseBody> deleteCard(@Body CardDeleteRequest request);

    @POST("api/start_add")
    Call<ResponseBody> startAddCard(@Body AddCardRequest request);

    @POST("api/cancel_add")
    Call<ResponseBody> cancelAddCard();

    // Master card
    @GET("api/master")
    Call<ResponseBody> getMasters();

    @POST("api/master/start")
    Call<ResponseBody> startMasterCard();

    @POST("api/master/cancel")
    Call<ResponseBody> cancelMasterCard();

    @POST("api/master/start_delete")
    Call<ResponseBody> startDeleteMaster();

    @POST("api/master/cancel_delete")
    Call<ResponseBody> cancelDeleteMaster();

    @POST("api/master/set")
    Call<ResponseBody> setMaster(@Body MasterSetRequest request);

    @POST("api/master/delete")
    Call<ResponseBody> deleteMaster(@Body MasterSetRequest request);

    // Remotes
    @GET("api/remotes")
    Call<List<RemoteItem>> getRemotes();

    @POST("api/start_remote_learn")
    Call<ResponseBody> startRemoteLearn();

    @POST("api/cancel_remote_learn")
    Call<ResponseBody> cancelRemoteLearn();

    @POST("api/remotes/delete")
    Call<ResponseBody> deleteRemote(@Body RemoteDeleteRequest request);

    // Unlock / vacation
    @POST("unlock")
    Call<ResponseBody> unlockDoor();

    @POST("api/vacation")
    Call<VacationResponse> toggleVacation();

    @POST("api/vacation")
    Call<VacationResponse> setVacation(@Body VacationModeRequest request);

    // Logs
    @GET("api/logs")
    Call<List<LogItem>> getLogs();

    @GET("api/logs/all")
    Call<List<LogItem>> getAllLogs();

    // Settings / Wi-Fi
    @GET("api/settings")
    Call<SettingsResponse> getSettings();

    @POST("api/settings")
    Call<ResponseBody> saveSettings(@Body SaveSettingsRequest request);

    @GET("api/wifi/scan")
    Call<List<WifiNetwork>> scanWifi();

    @POST("api/wifi/connect")
    Call<WifiConnectResponse> connectWifi(@Body WifiConnectRequest request);

    @GET("api/wifi/status")
    Call<WifiStatusResponse> wifiStatus();

    // Session/logout
    @GET("logout")
    Call<ResponseBody> logout();
}
