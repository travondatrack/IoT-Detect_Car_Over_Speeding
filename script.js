// Enhanced Mock data với thêm thông tin
const OVERSPEED_LIMIT = 60;
let cars = [
  {
    id: "CAR001",
    plate: "29A-12345",
    speed: 55,
    lat: 21.0285,
    lng: 105.8542,
    history: [],
    driver: "Nguyễn Văn A",
    lastUpdate: Date.now(),
  },
  {
    id: "CAR002",
    plate: "30B-67890",
    speed: 62,
    lat: 21.03,
    lng: 105.85,
    history: [],
    driver: "Trần Thị B",
    lastUpdate: Date.now(),
  },
  {
    id: "CAR003",
    plate: "31C-11122",
    speed: 48,
    lat: 21.027,
    lng: 105.86,
    history: [],
    driver: "Lê Văn C",
    lastUpdate: Date.now(),
  },
  {
    id: "CAR004",
    plate: "32D-33344",
    speed: 70,
    lat: 21.025,
    lng: 105.858,
    history: [],
    driver: "Phạm Thị D",
    lastUpdate: Date.now(),
  },
  {
    id: "CAR005",
    plate: "33E-55566",
    speed: 59,
    lat: 21.029,
    lng: 105.852,
    history: [],
    driver: "Hoàng Văn E",
    lastUpdate: Date.now(),
  },
  {
    id: "CAR006",
    plate: "34F-77788",
    speed: 61,
    lat: 21.031,
    lng: 105.856,
    history: [],
    driver: "Vũ Thị F",
    lastUpdate: Date.now(),
  },
  {
    id: "CAR007",
    plate: "35G-99900",
    speed: 45,
    lat: 21.026,
    lng: 105.857,
    history: [],
    driver: "Đỗ Văn G",
    lastUpdate: Date.now(),
  },
  {
    id: "CAR008",
    plate: "36H-22233",
    speed: 63,
    lat: 21.032,
    lng: 105.859,
    history: [],
    driver: "Bùi Thị H",
    lastUpdate: Date.now(),
  },
];

cars.forEach((car) => car.history.push({ time: Date.now(), speed: car.speed }));

let selectedCarId = cars[0].id;
let speedChart, speedDistributionChart, timelineChart;
let map;
let markers = {};
let notifications = [];
let isDarkMode = false;

// Initialize dashboard
function initDashboard() {
  updateStatsCards();
}

// Update statistics cards
function updateStatsCards() {
  const totalCars = cars.length;
  const overspeedCars = cars.filter(
    (car) => car.speed > OVERSPEED_LIMIT
  ).length;
  const avgSpeed = Math.round(
    cars.reduce((sum, car) => sum + car.speed, 0) / cars.length
  );
  const lastUpdate = new Date().toLocaleTimeString();

  document.getElementById("totalCars").textContent = totalCars;
  document.getElementById("overspeedCars").textContent = overspeedCars;
  document.getElementById("avgSpeed").textContent = avgSpeed;
  document.getElementById("lastUpdate").textContent = lastUpdate;
}

// Removed: renderSpeedDistributionChart (chart removed from dashboard)

// Removed: renderTimelineChart (chart removed from dashboard)

// Enhanced car table rendering with search and filter
function renderCarTable() {
  const tbody = document.querySelector("#car-table tbody");
  const searchTerm =
    document.getElementById("carSearch")?.value.toLowerCase() || "";
  const statusFilter = document.getElementById("statusFilter")?.value || "all";

  let filteredCars = cars.filter((car) => {
    const matchesSearch =
      car.plate.toLowerCase().includes(searchTerm) ||
      car.id.toLowerCase().includes(searchTerm);
    const matchesStatus =
      statusFilter === "all" ||
      (statusFilter === "normal" && car.speed <= OVERSPEED_LIMIT) ||
      (statusFilter === "overspeed" && car.speed > OVERSPEED_LIMIT);
    return matchesSearch && matchesStatus;
  });

  tbody.innerHTML = "";
  filteredCars.forEach((car) => {
    const tr = document.createElement("tr");
    tr.className = "car-row";
    tr.dataset.id = car.id;
    tr.innerHTML = `
      <td>${car.id}</td>
      <td>${car.plate}</td>
      <td>${car.speed}</td>
      <td><span class="${
        car.speed > OVERSPEED_LIMIT ? "status-overspeed" : "status-normal"
      }">
        ${car.speed > OVERSPEED_LIMIT ? "Vượt tốc độ" : "Bình thường"}
      </span></td>
      <td>
        <button class="btn btn-sm btn-primary" onclick="selectCar('${car.id}')">
          <i class="fas fa-eye"></i>
        </button>
      </td>
    `;
    tbody.appendChild(tr);
  });
}

// Enhanced notification system
function renderNotifications() {
  const overspeedCars = cars.filter((car) => car.speed > OVERSPEED_LIMIT);
  const notificationList = document.getElementById("notificationList");
  const noNotifications = document.getElementById("noNotifications");

  // Add new notifications for overspeed cars
  overspeedCars.forEach((car) => {
    const existingNotif = notifications.find(
      (n) => n.carId === car.id && n.type === "overspeed"
    );
    if (!existingNotif) {
      notifications.unshift({
        id: Date.now() + Math.random(),
        carId: car.id,
        type: "overspeed",
        message: `Xe ${car.plate} đang vượt tốc độ: ${car.speed} km/h`,
        time: new Date(),
        read: false,
      });
    }
  });

  // Remove resolved notifications
  notifications = notifications.filter((notif) => {
    if (notif.type === "overspeed") {
      const car = cars.find((c) => c.id === notif.carId);
      return car && car.speed > OVERSPEED_LIMIT;
    }
    return true;
  });

  if (notifications.length === 0) {
    notificationList.style.display = "none";
    noNotifications.style.display = "block";
  } else {
    notificationList.style.display = "block";
    noNotifications.style.display = "none";

    notificationList.innerHTML = notifications
      .slice(0, 10)
      .map(
        (notif) => `
      <div class="notification-item ${notif.type}">
        <div style="display: flex; justify-content: space-between; align-items: center;">
          <div>
            <strong>${notif.message}</strong>
            <div style="font-size: 0.8rem; color: #6b7280; margin-top: 0.25rem;">
              ${notif.time.toLocaleTimeString()}
            </div>
          </div>
          <button onclick="removeNotification('${
            notif.id
          }')" style="background: none; border: none; color: #6b7280; cursor: pointer;">
            <i class="fas fa-times"></i>
          </button>
        </div>
      </div>
    `
      )
      .join("");
  }
}

function removeNotification(id) {
  notifications = notifications.filter((n) => n.id != id);
  renderNotifications();
}

function clearAllNotifications() {
  notifications = [];
  renderNotifications();
}

// Enhanced chart rendering
function renderChart(carId) {
  const car = cars.find((c) => c.id === carId);
  if (!car) return;

  document.getElementById(
    "chart-title"
  ).innerHTML = `<i class="fas fa-chart-area"></i> Biểu đồ tốc độ xe ${car.plate}`;
  const ctx = document.getElementById("speedChart").getContext("2d");
  const labels = car.history.map((h) => new Date(h.time).toLocaleTimeString());
  const data = car.history.map((h) => h.speed);

  if (speedChart) speedChart.destroy();
  speedChart = new Chart(ctx, {
    type: "line",
    data: {
      labels,
      datasets: [
        {
          label: "Tốc độ (km/h)",
          data,
          borderColor: "#2563eb",
          backgroundColor: "rgba(37, 99, 235, 0.1)",
          pointBackgroundColor: data.map((s) =>
            s > OVERSPEED_LIMIT ? "#ef4444" : "#10b981"
          ),
          pointBorderColor: data.map((s) =>
            s > OVERSPEED_LIMIT ? "#ef4444" : "#10b981"
          ),
          pointRadius: 6,
          pointHoverRadius: 8,
          fill: true,
          tension: 0.4,
        },
      ],
    },
    options: {
      responsive: true,
      maintainAspectRatio: false,
      scales: {
        y: {
          beginAtZero: true,
          max: 100,
          grid: { color: "rgba(0,0,0,0.1)" },
        },
        x: {
          grid: { color: "rgba(0,0,0,0.1)" },
        },
      },
      plugins: {
        legend: { display: false },
        tooltip: {
          backgroundColor: "rgba(0,0,0,0.8)",
          titleColor: "white",
          bodyColor: "white",
          borderColor: "#2563eb",
          borderWidth: 1,
        },
      },
    },
  });
}

// Enhanced map rendering
function renderMap() {
  if (!map) {
    map = L.map("map").setView([21.0285, 105.8542], 14);
    L.tileLayer("https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png", {
      attribution: "© OpenStreetMap contributors",
    }).addTo(map);
  }

  Object.values(markers).forEach((m) => map.removeLayer(m));
  markers = {};

  cars.forEach((car) => {
    const icon = L.divIcon({
      className: "custom-marker",
      html: `<div class="marker-content ${
        car.speed > OVERSPEED_LIMIT ? "overspeed" : "normal"
      }">
        <i class="fas fa-car"></i>
      </div>`,
      iconSize: [30, 30],
      iconAnchor: [15, 15],
    });

    const marker = L.marker([car.lat, car.lng], { icon }).addTo(map);
    marker.bindPopup(`
      <div style="text-align: center;">
        <strong>${car.plate}</strong><br>
        Tốc độ: ${car.speed} km/h<br>
        Trạng thái: ${
          car.speed > OVERSPEED_LIMIT ? "Vượt tốc độ" : "Bình thường"
        }<br>
        <button onclick="selectCar('${
          car.id
        }')" class="btn btn-sm btn-primary" style="margin-top: 0.5rem;">
          Xem chi tiết
        </button>
      </div>
    `);
    markers[car.id] = marker;
  });

  // Add custom marker styles
  const style = document.createElement("style");
  style.textContent = `
    .custom-marker {
      background: none;
      border: none;
    }
    .marker-content {
      width: 30px;
      height: 30px;
      border-radius: 50%;
      display: flex;
      align-items: center;
      justify-content: center;
      color: white;
      font-size: 12px;
      box-shadow: 0 2px 8px rgba(0,0,0,0.3);
    }
    .marker-content.normal {
      background: #10b981;
    }
    .marker-content.overspeed {
      background: #ef4444;
      animation: pulse 1.5s infinite;
    }
    @keyframes pulse {
      0%, 100% { transform: scale(1); }
      50% { transform: scale(1.1); }
    }
  `;
  if (!document.querySelector("#marker-styles")) {
    style.id = "marker-styles";
    document.head.appendChild(style);
  }
}

// Data update simulation
function updateMockData() {
  cars.forEach((car) => {
    let delta = Math.floor(Math.random() * 11) - 5;
    car.speed = Math.max(30, Math.min(90, car.speed + delta));
    car.lat += (Math.random() - 0.5) * 0.0005;
    car.lng += (Math.random() - 0.5) * 0.0005;
    car.history.push({ time: Date.now(), speed: car.speed });
    car.lastUpdate = Date.now();

    if (car.history.length > 20) car.history.shift();
  });
}

// Car selection
function selectCar(carId) {
  selectedCarId = carId;
  renderChart(carId);

  // Navigate to chart section
  document
    .querySelectorAll(".nav-item")
    .forEach((i) => i.classList.remove("active"));
  document
    .querySelector('.nav-item[data-section="chart"]')
    .classList.add("active");
  document
    .querySelectorAll(".section-content")
    .forEach((s) => (s.style.display = "none"));
  document.getElementById("section-chart").style.display = "block";

  // Highlight table row
  document.querySelectorAll(".car-row").forEach((row) => {
    row.classList.toggle("selected", row.dataset.id === carId);
  });
}

// Real-time clock
function updateClock() {
  document.getElementById("realTimeClock").textContent =
    new Date().toLocaleTimeString();
}

// Dark mode toggle
function toggleDarkMode() {
  isDarkMode = !isDarkMode;
  document.documentElement.setAttribute(
    "data-theme",
    isDarkMode ? "dark" : "light"
  );
  document.querySelector("#darkModeToggle i").className = isDarkMode
    ? "fas fa-sun"
    : "fas fa-moon";
  localStorage.setItem("darkMode", isDarkMode);
}

// Export data functionality
function exportData() {
  const dataToExport = {
    timestamp: new Date().toISOString(),
    cars: cars.map((car) => ({
      id: car.id,
      plate: car.plate,
      speed: car.speed,
      status: car.speed > OVERSPEED_LIMIT ? "overspeed" : "normal",
      location: { lat: car.lat, lng: car.lng },
      driver: car.driver,
    })),
    statistics: {
      totalCars: cars.length,
      overspeedCars: cars.filter((car) => car.speed > OVERSPEED_LIMIT).length,
      avgSpeed: Math.round(
        cars.reduce((sum, car) => sum + car.speed, 0) / cars.length
      ),
    },
  };

  const blob = new Blob([JSON.stringify(dataToExport, null, 2)], {
    type: "application/json",
  });
  const url = URL.createObjectURL(blob);
  const a = document.createElement("a");
  a.href = url;
  a.download = `iot-car-data-${Date.now()}.json`;
  a.click();
  URL.revokeObjectURL(url);
}

// Enhanced event listeners
document.addEventListener("DOMContentLoaded", () => {
  // Load saved dark mode preference
  const savedDarkMode = localStorage.getItem("darkMode") === "true";
  if (savedDarkMode) {
    toggleDarkMode();
  }

  // Initialize all components
  initDashboard();
  renderCarTable();
  renderNotifications();
  renderChart(selectedCarId);
  renderMap();
  selectCar(selectedCarId);
  updateClock();

  // Set up intervals
  setInterval(updateClock, 1000);
  setInterval(() => {
    updateMockData();
    updateStatsCards();
    renderCarTable();
    renderNotifications();
    renderChart(selectedCarId);
    renderMap();
  }, 5000);

  // Event listeners for controls
  document
    .getElementById("darkModeToggle")
    .addEventListener("click", toggleDarkMode);
  document.getElementById("refreshData").addEventListener("click", () => {
    updateMockData();
    updateStatsCards();
    renderCarTable();
    renderNotifications();
    renderChart(selectedCarId);
    renderMap();
  });
  document.getElementById("exportData").addEventListener("click", exportData);
  document
    .getElementById("clearNotifications")
    .addEventListener("click", clearAllNotifications);

  // Search and filter
  document
    .getElementById("carSearch")
    ?.addEventListener("input", renderCarTable);
  document
    .getElementById("statusFilter")
    ?.addEventListener("change", renderCarTable);

  // Table click handler
  document.querySelector("#car-table")?.addEventListener("click", (e) => {
    const tr = e.target.closest("tr");
    if (tr && tr.dataset.id) {
      selectCar(tr.dataset.id);
    }
  });

  // Navigation handled by inline script in index.html
  // Add map resize on map section show
  const navItems = document.querySelectorAll(".nav-item");
  navItems.forEach((item) => {
    item.addEventListener("click", () => {
      // Trigger resize for charts/map when switching sections
      setTimeout(() => {
        if (item.dataset.section === "chart" && speedChart) {
          speedChart.resize();
        }
        if (item.dataset.section === "map" && map) {
          map.invalidateSize();
        }
      }, 100);
    });
  });
});

// Global functions for HTML onclick handlers
window.selectCar = selectCar;
window.removeNotification = removeNotification;
