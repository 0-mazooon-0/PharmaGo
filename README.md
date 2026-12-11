## 📦 Pharma-GO

![Project Logo](./documentation/111.jpg)

Pharma-Go is a very simple pharmacy application that facilitates searching and buying medicines for the customers. Pharmacists can also manage the pharmacy stock easily from the app.

These are the functionalities a customer has:

Searching medicines,
Reviewing the price and description of this medicine,
Cart to add or remove medicines,
Uploading a prescription as a PDF,
Pay and checkout

The pharmacist's also can manage stock by: 
Adding
Removing medicines
Update the price of an existing medicine.


## How to Run

### Prerequisites

* **C++17 Compiler:** GCC (`g++` 9+), Clang (10+), or MSVC (Visual Studio 2019/2022)
* **CMake:** Version `3.16` or higher
* **Git:** Required by CMake `FetchContent` to download dependencies automatically on the first build
* **Internet Connection (First Build Only):** CMake automatically fetches [Crow](https://github.com/CrowCpp/Crow) (`v1.2.0`), standalone [Asio](https://github.com/chriskohlhoff/asio) (`1.30.2`), and [nlohmann/json](https://github.com/nlohmann/json) (`v3.11.3`)

> **Windows (Git Bash / UCRT64) Quick Setup:** If `cmake` or `g++` is not installed yet, run:
> ```bash
> winget install -e --id Kitware.CMake
> winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT
> ```
> Restart your terminal afterward so the updated `PATH` takes effect.

---

### Project Structure

```text
pharmago-backend/
├── CMakeLists.txt
├── frontend/
│   └── PharmaGo.html        # Web UI served by Crow at http://localhost:8080
├── include/
│   ├── Models.hpp           # Domain models (Medicine, Customer, CartItem, Order)
│   ├── Observer.hpp         # Observer pattern (Subject, Observer, Views & Alerts)
│   ├── Singleton.hpp        # Singleton pattern (MedicineStore, SessionManager)
│   ├── Strategy.hpp         # Strategy pattern (SortBehaviour & sorting algorithms)
│   ├── Decorator.hpp        # Decorator pattern (Cart, Discount, Tax, DeliveryFee)
│   └── Command.hpp          # Command pattern (Add, Remove, Checkout, Undo, History)
└── src/
    └── main.cpp             # Crow HTTP REST API & static frontend route