package com.example.testapp.ui.adapters;

import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ImageView;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.recyclerview.widget.RecyclerView;

import com.example.testapp.R;
import com.example.testapp.ui.models.MenuItemModel;

import java.util.List;

public class MenuAdapter extends RecyclerView.Adapter<MenuAdapter.MenuVH> {

    public interface OnMenuClickListener {
        void onMenuClick(int position);
    }

    private final List<MenuItemModel> items;
    private final OnMenuClickListener listener;

    public MenuAdapter(List<MenuItemModel> items, OnMenuClickListener listener) {
        this.items = items;
        this.listener = listener;
    }

    @NonNull
    @Override
    public MenuVH onCreateViewHolder(@NonNull ViewGroup parent, int viewType) {
        View v = LayoutInflater.from(parent.getContext()).inflate(R.layout.item_menu, parent, false);
        return new MenuVH(v);
    }

    @Override
    public void onBindViewHolder(@NonNull MenuVH holder, int position) {
        MenuItemModel item = items.get(position);
        holder.txtTitle.setText(item.getTitle());
        holder.imgIcon.setImageResource(item.getIconRes());
        holder.itemView.setOnClickListener(v -> listener.onMenuClick(holder.getAdapterPosition()));
    }

    @Override
    public int getItemCount() {
        return items.size();
    }

    static class MenuVH extends RecyclerView.ViewHolder {
        final ImageView imgIcon;
        final TextView txtTitle;
        MenuVH(@NonNull View itemView) {
            super(itemView);
            imgIcon = itemView.findViewById(R.id.imgIcon);
            txtTitle = itemView.findViewById(R.id.txtTitle);
        }
    }
}

