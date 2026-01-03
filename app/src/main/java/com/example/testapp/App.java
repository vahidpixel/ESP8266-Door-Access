package com.example.testapp;

import android.app.Application;

import com.example.testapp.data.SessionManager;

public class App extends Application {
    @Override
    public void onCreate() {
        super.onCreate();
        SessionManager.init(this);
    }
}

