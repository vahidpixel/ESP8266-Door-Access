package com.example.testapp.network.models;

public class FirstLoginResponse {
    // ESP returns { "isFirstLogin": true/false }
    private boolean isFirstLogin;

    public boolean isFirstLogin() {
        return isFirstLogin;
    }
}
