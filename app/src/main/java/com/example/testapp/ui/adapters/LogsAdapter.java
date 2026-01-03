package com.example.testapp.ui.adapters;

import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.recyclerview.widget.RecyclerView;

import com.example.testapp.R;
import com.example.testapp.network.models.LogItem;

import java.util.List;

public class LogsAdapter extends RecyclerView.Adapter<LogsAdapter.LogVH> {

    private final List<LogItem> items;

    public LogsAdapter(List<LogItem> items) {
        this.items = items;
    }

    public void update(List<LogItem> data) {
        items.clear();
        items.addAll(data);
        notifyDataSetChanged();
    }

    @NonNull
    @Override
    public LogVH onCreateViewHolder(@NonNull ViewGroup parent, int viewType) {
        View v = LayoutInflater.from(parent.getContext()).inflate(R.layout.item_log, parent, false);
        return new LogVH(v);
    }

    @Override
    public void onBindViewHolder(@NonNull LogVH holder, int position) {
        LogItem item = items.get(position);
        holder.txtName.setText(item.getName());
        holder.txtTime.setText(item.getTime() == null || item.getTime().isEmpty() ? "-" : item.getTime());
        holder.txtDate.setText(item.getDate() == null || item.getDate().isEmpty() ? "ساعتی وجود ندارد" : item.getDate());
    }

    @Override
    public int getItemCount() {
        return items.size();
    }

    static class LogVH extends RecyclerView.ViewHolder {
        final TextView txtName, txtTime, txtDate;
        LogVH(@NonNull View itemView) {
            super(itemView);
            txtName = itemView.findViewById(R.id.colName);
            txtTime = itemView.findViewById(R.id.colTime);
            txtDate = itemView.findViewById(R.id.colDate);
        }
    }
}

