#include "crow.h"
#include "crow/middlewares/cors.h"
#include "Models.hpp"
#include "Observer.hpp"
#include "Singleton.hpp"
#include "Strategy.hpp"
#include "Decorator.hpp"
#include "Command.hpp"
#include <unordered_map>
#include <mutex>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <mutex>
#ifdef DELETE
#undef DELETE
#endif

// Per-customer controller registry (CartService)
class CartService {
private:
    std::unordered_map<int, std::shared_ptr<ShoppingController>> controllers_;
    std::shared_ptr<OrderHistory> order_history_;
    mutable std::mutex mtx_;

public:
    CartService() : order_history_(std::make_shared<OrderHistory>()) {}

    std::shared_ptr<ShoppingController> getController(int acc_number) {
        std::lock_guard<std::mutex> lock(mtx_);
        auto it = controllers_.find(acc_number);
        if (it == controllers_.end()) {
            auto ctrl = std::make_shared<ShoppingController>(acc_number, order_history_);
            controllers_[acc_number] = ctrl;
            return ctrl;
        }
        return it->second;
    }

    std::shared_ptr<OrderHistory> getOrderHistory() const { return order_history_; }
};

int main() {
crow::App<crow::CORSHandler> app;
    auto& cors = app.get_middleware<crow::CORSHandler>();
    cors.global()
        .origin("*")
        .methods(crow::HTTPMethod::GET, crow::HTTPMethod::POST,
                 crow::HTTPMethod::PUT, crow::HTTPMethod::DELETE,
                 crow::HTTPMethod::OPTIONS)
        .headers("Content-Type", "Authorization");

    CROW_ROUTE(app, "/").methods(crow::HTTPMethod::GET)([]() {
        std::ifstream file("frontend/PharmaGo.html");
        if (!file.is_open()) {
            return crow::response(404, "frontend/PharmaGo.html not found");
        }
        std::ostringstream buffer;
        buffer << file.rdbuf();
        crow::response res(buffer.str());
        res.set_header("Content-Type", "text/html; charset=UTF-8");
        return res;
    });

    // 1. Register Concrete Observers onto MedicineStore Singleton
    auto customerView   = std::make_shared<CustomerMedicineView>();
    auto pharmacistView = std::make_shared<PharmacistInventoryView>(15);
    auto cartView       = std::make_shared<CartView>();

    auto& store = MedicineStore::getInstance();
    store.subscribe(customerView);
    store.subscribe(pharmacistView);
    store.subscribe(cartView);

    CartService cartService;

    // ==================== AUTH & REGISTRATION ====================

    CROW_ROUTE(app, "/api/customers/register").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req) {
        try {
            auto body = json::parse(req.body);
            Location loc{
                body.value("city", "Cairo"),
                body.value("street", ""),
                body.value("building", "")
            };
            int accId = SessionManager::getInstance().registerCustomer(
                body.value("name", ""),
                body.value("phone", ""),
                body.value("password", ""),
                loc
            );
            json res = {{"status", "created"}, {"acc_number", accId}};
            return crow::response(201, res.dump());
        } catch (const std::exception& e) {
            return crow::response(400, json{{"error", e.what()}}.dump());
        }
    });

    CROW_ROUTE(app, "/api/customers/login").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req) {
        auto body = json::parse(req.body, nullptr, false);
        if (body.is_discarded()) return crow::response(400, R"({"error":"Invalid JSON"})");

        int acc = body.value("acc_number", 0);
        std::string pass = body.value("password", "");
        auto session = SessionManager::getInstance().loginCustomer(acc, pass);
        if (!session.has_value()) {
            return crow::response(401, R"({"error":"Invalid Account ID or Password"})");
        }
        json res = {
            {"token", session->first},
            {"acc_number", session->second.acc_number},
            {"name", session->second.name}
        };
        return crow::response(200, res.dump());
    });

    CROW_ROUTE(app, "/api/pharmacist/login").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req) {
        auto body = json::parse(req.body, nullptr, false);
        if (body.is_discarded()) return crow::response(400, R"({"error":"Invalid JSON"})");

        auto token = SessionManager::getInstance().loginPharmacist(
            body.value("username", ""),
            body.value("password", "")
        );
        if (!token.has_value()) {
            return crow::response(401, R"({"error":"Invalid pharmacist credentials"})");
        }
        return crow::response(200, json{{"token", *token}}.dump());
    });

    // ==================== MEDICINE CATALOG (STRATEGY) ====================

    // GET /api/medicines?search=pan&sort=price&reversed=true&keyword=pain
    CROW_ROUTE(app, "/api/medicines").methods(crow::HTTPMethod::GET)
    ([](const crow::request& req) {
        MedicineCatalog catalog;
        std::string search   = req.url_params.get("search")   ? req.url_params.get("search")   : "";
        std::string sortMode = req.url_params.get("sort")     ? req.url_params.get("sort")     : "name";
        std::string keyword  = req.url_params.get("keyword")  ? req.url_params.get("keyword")  : "";
        bool reversed        = req.url_params.get("reversed") && std::string(req.url_params.get("reversed")) == "true";

        if (sortMode == "price") {
            catalog.setSortMethod(std::make_unique<SortByPrice>());
        } else if (sortMode == "description") {
            catalog.setSortMethod(std::make_unique<SortByKeywordDescription>(keyword));
        } else {
            catalog.setSortMethod(std::make_unique<SortByName>());
        }
        catalog.setReversed(reversed);

        auto meds = catalog.browse(search);
        json arr = json::array();
        for (const auto& m : meds) arr.push_back(m.toJson());
        return crow::response(200, json{{"medicines", arr}}.dump());
    });

    // ==================== CART & CHECKOUT (COMMAND + DECORATOR) ====================

    CROW_ROUTE(app, "/api/cart/add").methods(crow::HTTPMethod::POST)
    ([&cartService](const crow::request& req) {
        auto auth = SessionManager::getInstance().validateCustomerToken(req.get_header_value("Authorization"));
        if (!auth.has_value()) return crow::response(401, R"({"error":"Unauthorized"})");

        try {
            auto body = json::parse(req.body);
            auto ctrl = cartService.getController(*auth);
            ctrl->onAddItem(body.at("name").get<std::string>(), body.value("qty", 1));
            return crow::response(200, R"({"status":"added"})");
        } catch (const std::exception& e) {
            return crow::response(400, json{{"error", e.what()}}.dump());
        }
    });

    CROW_ROUTE(app, "/api/cart/remove").methods(crow::HTTPMethod::POST)
    ([&cartService](const crow::request& req) {
        auto auth = SessionManager::getInstance().validateCustomerToken(req.get_header_value("Authorization"));
        if (!auth.has_value()) return crow::response(401, R"({"error":"Unauthorized"})");

        try {
            auto body = json::parse(req.body);
            auto ctrl = cartService.getController(*auth);
            ctrl->onRemoveItem(body.at("name").get<std::string>(), body.value("qty", 1));
            return crow::response(200, R"({"status":"removed"})");
        } catch (const std::exception& e) {
            return crow::response(400, json{{"error", e.what()}}.dump());
        }
    });

    CROW_ROUTE(app, "/api/cart/undo").methods(crow::HTTPMethod::POST)
    ([&cartService](const crow::request& req) {
        auto auth = SessionManager::getInstance().validateCustomerToken(req.get_header_value("Authorization"));
        if (!auth.has_value()) return crow::response(401, R"({"error":"Unauthorized"})");

        auto ctrl = cartService.getController(*auth);
        bool undone = ctrl->onUndo();
        if (!undone) return crow::response(400, R"({"error":"Nothing to undo"})");
        return crow::response(200, R"({"status":"undone"})");
    });

    // GET /api/cart?discount=10&tax=0.14&delivery=20
    CROW_ROUTE(app, "/api/cart").methods(crow::HTTPMethod::GET)
    ([&cartService, &cartView](const crow::request& req) {
        auto auth = SessionManager::getInstance().validateCustomerToken(req.get_header_value("Authorization"));
        if (!auth.has_value()) return crow::response(401, R"({"error":"Unauthorized"})");

        double discount = req.url_params.get("discount") ? std::stod(req.url_params.get("discount")) : 0.0;
        double tax      = req.url_params.get("tax")      ? std::stod(req.url_params.get("tax"))      : 0.14;
        double delivery = req.url_params.get("delivery") ? std::stod(req.url_params.get("delivery")) : 20.0;

        auto ctrl = cartService.getController(*auth);
        auto pricedCart = ctrl->buildPricedCart(discount, tax, delivery);

        json itemsJson = json::array();
        for (const auto& item : ctrl->getCart()->getItems()) itemsJson.push_back(item.toJson());

        json res = {
            {"items", itemsJson},
            {"subtotal", ctrl->getCart()->getSubtotal()},
            {"final_total", pricedCart->getTotal()},
            {"breakdown", pricedCart->getBreakdown()},
            {"warnings", cartView->getWarnings()}
        };
        return crow::response(200, res.dump());
    });

    CROW_ROUTE(app, "/api/checkout").methods(crow::HTTPMethod::POST)
    ([&cartService](const crow::request& req) {
        auto auth = SessionManager::getInstance().validateCustomerToken(req.get_header_value("Authorization"));
        if (!auth.has_value()) return crow::response(401, R"({"error":"Unauthorized"})");

        try {
            auto body = req.body.empty() ? json::object() : json::parse(req.body);
            double discount = body.value("discount", 0.0);
            double tax      = body.value("tax", 0.14);
            double delivery = body.value("delivery", 20.0);

            auto ctrl = cartService.getController(*auth);
            std::string orderId = ctrl->onCheckout(discount, tax, delivery);
            return crow::response(200, json{{"status", "paid"}, {"order_id", orderId}}.dump());
        } catch (const std::exception& e) {
            return crow::response(400, json{{"error", e.what()}}.dump());
        }
    });

    CROW_ROUTE(app, "/api/orders").methods(crow::HTTPMethod::GET)
    ([&cartService](const crow::request& req) {
        auto auth = SessionManager::getInstance().validateCustomerToken(req.get_header_value("Authorization"));
        if (!auth.has_value()) return crow::response(401, R"({"error":"Unauthorized"})");

        auto orders = cartService.getOrderHistory()->getOrdersForCustomer(*auth);
        json arr = json::array();
        for (const auto& o : orders) arr.push_back(o.toJson());
        return crow::response(200, json{{"orders", arr}}.dump());
    });

    // ==================== PHARMACIST INVENTORY MANAGEMENT ====================

    CROW_ROUTE(app, "/api/pharmacist/medicines").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req) {
        if (!SessionManager::getInstance().validatePharmacistToken(req.get_header_value("Authorization"))) {
            return crow::response(401, R"({"error":"Pharmacist authorization required"})");
        }
        auto body = json::parse(req.body, nullptr, false);
        if (body.is_discarded()) return crow::response(400, R"({"error":"Invalid JSON"})");

        Pharmacist pharma;
        bool ok = pharma.addMedicine(
            body.value("name", ""),
            body.value("price", -1.0),
            body.value("description", "No description"),
            body.value("stock", 100)
        );
        if (!ok) return crow::response(409, R"({"error":"Medicine already exists or invalid fields"})");
        return crow::response(201, R"({"status":"medicine_added"})");
    });

    CROW_ROUTE(app, "/api/pharmacist/medicines/<string>").methods(crow::HTTPMethod::PUT)
    ([](const crow::request& req, const std::string& name) {
        if (!SessionManager::getInstance().validatePharmacistToken(req.get_header_value("Authorization"))) {
            return crow::response(401, R"({"error":"Pharmacist authorization required"})");
        }
        auto body = json::parse(req.body, nullptr, false);
        if (body.is_discarded()) return crow::response(400, R"({"error":"Invalid JSON"})");

        std::optional<double> price = body.contains("price") ? std::optional<double>(body["price"].get<double>()) : std::nullopt;
        std::optional<int> stock    = body.contains("stock") ? std::optional<int>(body["stock"].get<int>()) : std::nullopt;

        Pharmacist pharma;
        if (!pharma.updateMedicine(name, price, stock)) {
            return crow::response(404, R"({"error":"Medicine not found"})");
        }
        return crow::response(200, R"({"status":"medicine_updated"})");
    });

    CROW_ROUTE(app, "/api/pharmacist/medicines/<string>").methods(crow::HTTPMethod::DELETE)
    ([](const crow::request& req, const std::string& name) {
        if (!SessionManager::getInstance().validatePharmacistToken(req.get_header_value("Authorization"))) {
            return crow::response(401, R"({"error":"Pharmacist authorization required"})");
        }
        Pharmacist pharma;
        if (!pharma.removeMedicine(name)) {
            return crow::response(404, R"({"error":"Medicine not found"})");
        }
        return crow::response(200, R"({"status":"medicine_removed"})");
    });

    CROW_ROUTE(app, "/api/pharmacist/alerts").methods(crow::HTTPMethod::GET)
    ([&pharmacistView](const crow::request& req) {
        if (!SessionManager::getInstance().validatePharmacistToken(req.get_header_value("Authorization"))) {
            return crow::response(401, R"({"error":"Pharmacist authorization required"})");
        }
        return crow::response(200, json{{"alerts", pharmacistView->getAlerts()}}.dump());
    });

    app.port(8080).multithreaded().run();
    return 0;
}