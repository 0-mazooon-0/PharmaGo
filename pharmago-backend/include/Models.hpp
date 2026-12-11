#pragma once
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

struct Medicine {
    std::string name;
    double price = 0.0;
    std::string description;
    int stock = 0;

    json toJson() const {
        return {
            {"name", name},
            {"price", price},
            {"description", description},
            {"stock", stock}
        };
    }
};

struct Location {
    std::string city;
    std::string streetname;
    std::string building;

    json toJson() const {
        return {{"city", city}, {"streetname", streetname}, {"building", building}};
    }

    static Location fromJson(const json& j) {
        return {j.value("city", "Cairo"), j.value("streetname", ""), j.value("building", "")};
    }
};

struct PersonalInfo {
    std::string name;
    std::string password;
    int acc_number = 0;
    std::string phone;
    Location location;

    json toJson() const {
        return {
            {"name", name},
            {"password", password},
            {"acc_number", acc_number},
            {"phone", phone},
            {"location", location.toJson()}
        };
    }

    static PersonalInfo fromJson(const json& j) {
        return {
            j.value("name", ""),
            j.value("password", ""),
            j.value("acc_number", 0),
            j.value("phone", ""),
            j.contains("location") ? Location::fromJson(j["location"]) : Location{}
        };
    }
};

struct CartItem {
    std::string name;
    int qty = 0;
    double price = 0.0;

    json toJson() const {
        return {
            {"name", name},
            {"qty", qty},
            {"price", price},
            {"subtotal", price * qty}
        };
    }
};

struct Order {
    std::string order_id;
    int acc_number = 0;
    std::string date;
    double subtotal = 0.0;
    double total = 0.0;
    std::vector<CartItem> items;

    json toJson() const {
        json arr = json::array();
        for (const auto& item : items) arr.push_back(item.toJson());
        return {
            {"order_id", order_id},
            {"acc_number", acc_number},
            {"date", date},
            {"subtotal", subtotal},
            {"total", total},
            {"items", arr}
        };
    }
};

struct StockEvent {
    std::string medicine_name;
    int new_stock = 0;
    double new_price = 0.0;
    std::string action; // "ADDED", "UPDATED", "REMOVED", "DEDUCTED", "RESTORED"
};