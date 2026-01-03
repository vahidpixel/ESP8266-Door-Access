package com.example.testapp.network.dto;

public class SaveSettingsRequest {
    private String staSsid;
    private String staPassword;
    private String apSsid;
    private String apPassword;
    private boolean hideAp;

    public SaveSettingsRequest(String staSsid, String staPassword, String apSsid, String apPassword, boolean hideAp) {
        this.staSsid = staSsid;
        this.staPassword = staPassword;
        this.apSsid = apSsid;
        this.apPassword = apPassword;
        this.hideAp = hideAp;
    }
}

