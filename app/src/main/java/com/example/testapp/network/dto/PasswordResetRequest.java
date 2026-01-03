package com.example.testapp.network.dto;

public class PasswordResetRequest {
    private String token;
    private String newPassword;

    public PasswordResetRequest(String token, String newPassword) {
        this.token = token;
        this.newPassword = newPassword;
    }
}

