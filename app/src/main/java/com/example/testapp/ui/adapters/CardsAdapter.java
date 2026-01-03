package com.example.testapp.ui.adapters;

import android.graphics.Color;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.recyclerview.widget.RecyclerView;

import com.example.testapp.R;
import com.example.testapp.network.models.CardItem;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.card.MaterialCardView;

import java.util.List;

public class CardsAdapter extends RecyclerView.Adapter<CardsAdapter.CardVH> {

    public interface OnCardDeleteListener {
        void onDelete(CardItem item);
    }

    private final List<CardItem> items;
    private final OnCardDeleteListener listener;

    public CardsAdapter(List<CardItem> items, OnCardDeleteListener listener) {
        this.items = items;
        this.listener = listener;
    }

    public void update(List<CardItem> newItems) {
        items.clear();
        items.addAll(newItems);
        notifyDataSetChanged();
    }

    @NonNull
    @Override
    public CardVH onCreateViewHolder(@NonNull ViewGroup parent, int viewType) {
        View v = LayoutInflater.from(parent.getContext()).inflate(R.layout.item_card, parent, false);
        return new CardVH(v);
    }

    @Override
    public void onBindViewHolder(@NonNull CardVH holder, int position) {
        CardItem item = items.get(position);
        holder.txtName.setText(item.getName());
        holder.txtUid.setText(item.getUid());
        if (item.isMaster()) {
            holder.card.setCardBackgroundColor(Color.parseColor("#FFF59D"));
            holder.btnDelete.setVisibility(View.GONE);
        } else {
            holder.card.setCardBackgroundColor(holder.defaultColor);
            holder.btnDelete.setVisibility(View.VISIBLE);
        }
        holder.btnDelete.setOnClickListener(v -> listener.onDelete(item));
    }

    @Override
    public int getItemCount() {
        return items.size();
    }

    static class CardVH extends RecyclerView.ViewHolder {
        final TextView txtName;
        final TextView txtUid;
        final MaterialButton btnDelete;
        final MaterialCardView card;
        final int defaultColor;
        CardVH(@NonNull View itemView) {
            super(itemView);
            card = (MaterialCardView) itemView;
            txtName = itemView.findViewById(R.id.txtName);
            txtUid = itemView.findViewById(R.id.txtUid);
            btnDelete = itemView.findViewById(R.id.btnDelete);
            defaultColor = card.getCardBackgroundColor().getDefaultColor();
        }
    }
}

