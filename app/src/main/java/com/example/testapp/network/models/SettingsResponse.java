package com.example.testapp.network.models;

public class SettingsResponse {
    private String staSsid;
    private boolean staConnected;
    private String apSsid;
    private String apPassword;
    private boolean hideAp;

    public String getStaSsid() {
        return staSsid;
    }

    public boolean isStaConnected() {
        return staConnected;
    }

    public String getApSsid() {
        return apSsid;
    }

    public String getApPassword() {
        return apPassword;
    }

    public boolean isHideAp() {
        return hideAp;
    }
}

