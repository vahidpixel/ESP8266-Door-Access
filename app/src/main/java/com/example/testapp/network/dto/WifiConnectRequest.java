package com.example.testapp.network.dto;

public class WifiConnectRequest {
    private String ssid;
    private String password;

    public WifiConnectRequest(String ssid, String password) {
        this.ssid = ssid;
        this.password = password;
    }
}

