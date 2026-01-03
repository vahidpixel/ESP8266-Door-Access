package com.example.testapp.ui.models;

public class MenuItemModel {
    private final String title;
    private final int iconRes;

    public MenuItemModel(String title, int iconRes) {
        this.title = title;
        this.iconRes = iconRes;
    }

    public String getTitle() {
        return title;
    }

    public int getIconRes() {
        return iconRes;
    }
}

