package com.example.testapp.ui.adapters;

import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.recyclerview.widget.RecyclerView;

import com.example.testapp.R;
import com.example.testapp.network.models.RemoteItem;
import com.google.android.material.button.MaterialButton;

import java.util.List;

public class RemotesAdapter extends RecyclerView.Adapter<RemotesAdapter.RemoteVH> {

    public interface OnRemoteDeleteListener {
        void onDelete(RemoteItem item);
    }

    private final List<RemoteItem> items;
    private final OnRemoteDeleteListener listener;

    public RemotesAdapter(List<RemoteItem> items, OnRemoteDeleteListener listener) {
        this.items = items;
        this.listener = listener;
    }

    public void update(List<RemoteItem> newItems) {
        items.clear();
        items.addAll(newItems);
        notifyDataSetChanged();
    }

    @NonNull
    @Override
    public RemoteVH onCreateViewHolder(@NonNull ViewGroup parent, int viewType) {
        View v = LayoutInflater.from(parent.getContext()).inflate(R.layout.item_remote, parent, false);
        return new RemoteVH(v);
    }

    @Override
    public void onBindViewHolder(@NonNull RemoteVH holder, int position) {
        RemoteItem item = items.get(position);
        holder.txtName.setText(item.getName());
        holder.btnDelete.setOnClickListener(v -> listener.onDelete(item));
    }

    @Override
    public int getItemCount() {
        return items.size();
    }

    static class RemoteVH extends RecyclerView.ViewHolder {
        final TextView txtName;
        final MaterialButton btnDelete;
        RemoteVH(@NonNull View itemView) {
            super(itemView);
            txtName = itemView.findViewById(R.id.txtRemoteName);
            btnDelete = itemView.findViewById(R.id.btnDeleteRemote);
        }
    }
}

