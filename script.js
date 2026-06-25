// ================= CẤU HÌNH API =================
const APP_CONFIG = window.APP_CONFIG || {};
const API_BASE_URL = APP_CONFIG.API_BASE_URL || "http://localhost:5000"; // Flask backend API
const CHATBOT_API_URL = APP_CONFIG.CHATBOT_API_URL || API_BASE_URL; // Chatbot API
const OVERSPEED_LIMIT = 50; // Giống với backend

// ================= BIẾN TOÀN CỤC =================
let cars = [];
let selectedCarId = null;
let speedChart, speedDistributionChart, timelineChart;
let map;
let markers = {};
let notifications = [];
let isDarkMode = false;
let lastSeenViolationId = 0; // Track last seen violation
let isFirstLoad = true; // Prevent notification on first load

// ================= HÀM GỌI API =================

async function fetchVehicles() {
  try {
    const response = await fetch(`${API_BASE_URL}/api/vehicles`);
    const result = await response.json();

    if (result.status === "success") {
      // Chuyển đổi dữ liệu từ DB sang format frontend
      const previousCars = [...cars];
      cars = result.data.map((vehicle) => ({
        id: `VEH${vehicle.id}`,
        dbId: vehicle.id,
        plate: vehicle.license_plate || "Unknown",
        speed: parseFloat(vehicle.speed) || 0,
        lat: 21.0285 + (Math.random() - 0.5) * 0.01, // Random vị trí gần Hà Nội
        lng: 105.8542 + (Math.random() - 0.5) * 0.01,
        history: [
          {
            time: new Date(vehicle.date).getTime(),
            speed: parseFloat(vehicle.speed) || 0,
          },
        ],
        lastUpdate: new Date(vehicle.date).getTime(),
        isOverspeed: vehicle.is_overspeed === 1 || vehicle.is_overspeed === "1",
        imagePath: vehicle.image_path,
      }));

      // Check for new speeding violations (only after first load)
      if (!isFirstLoad && previousCars.length > 0) {
        checkForNewSpeedingViolations(previousCars, cars);
      }
      isFirstLoad = false;

      if (cars.length > 0 && !selectedCarId) {
        selectedCarId = cars[0].id;
      }

      return true;
    }
    return false;
  } catch (error) {
    console.error("Lỗi khi lấy dữ liệu xe:", error);
    return false;
  }
}

async function fetchStats() {
  try {
    const response = await fetch(`${API_BASE_URL}/api/stats`);
    const result = await response.json();

    if (result.status === "success") {
      return result.data;
    }
    return null;
  } catch (error) {
    console.error("Lỗi khi lấy thống kê:", error);
    return null;
  }
}

async function fetchRecentViolations() {
  try {
    // Lấy last seen violation ID để chỉ fetch vi phạm mới
    const lastId = lastSeenViolationId || 0;
    const response = await fetch(
      `${API_BASE_URL}/api/violations?last_id=${lastId}`
    );
    const result = await response.json();

    if (result.status === "success") {
      // Update last seen violation ID
      if (result.data.length > 0) {
        const maxId = Math.max(...result.data.map((v) => v.id));
        if (maxId > lastSeenViolationId) {
          lastSeenViolationId = maxId;
        }
      }
      return result.data;
    }
    return [];
  } catch (error) {
    console.error("Lỗi khi lấy vi phạm gần đây:", error);
    return [];
  }
}

// ================= CẬP NHẬT DỮ LIỆU =================

// Initialize dashboard
async function initDashboard() {
  await fetchVehicles();
  await updateStatsCards();
}

// Update statistics cards
async function updateStatsCards() {
  const stats = await fetchStats();

  if (stats) {
    document.getElementById("totalCars").textContent = stats.totalCars;
    document.getElementById("overspeedCars").textContent = stats.overspeedCars;
    document.getElementById("avgSpeed").textContent = stats.avgSpeed;
    document.getElementById("lastUpdate").textContent = new Date(
      stats.lastUpdate
    ).toLocaleTimeString();
  } else {
    // Fallback nếu API lỗi
    const totalCars = cars.length;
    const overspeedCars = cars.filter((car) => car.isOverspeed).length;
    const avgSpeed =
      cars.length > 0
        ? Math.round(
            cars.reduce((sum, car) => sum + car.speed, 0) / cars.length
          )
        : 0;
    const lastUpdate = new Date().toLocaleTimeString();

    document.getElementById("totalCars").textContent = totalCars;
    document.getElementById("overspeedCars").textContent = overspeedCars;
    document.getElementById("avgSpeed").textContent = avgSpeed;
    document.getElementById("lastUpdate").textContent = lastUpdate;
  }
}

// Removed: renderSpeedDistributionChart (chart removed from dashboard)

// Removed: renderTimelineChart (chart removed from dashboard)

// Enhanced car table rendering with search and filter
function renderCarTable() {
  const tbody = document.querySelector("#car-table tbody");
  if (!tbody) {
    console.warn("Table body not found");
    return;
  }

  const searchTerm =
    document.getElementById("carSearch")?.value.toLowerCase() || "";
  const statusFilter = document.getElementById("statusFilter")?.value || "all";

  console.log("Filtering with:", {
    searchTerm,
    statusFilter,
    totalCars: cars.length,
  });

  let filteredCars = cars.filter((car) => {
    const matchesSearch =
      car.plate.toLowerCase().includes(searchTerm) ||
      car.id.toLowerCase().includes(searchTerm);
    const matchesStatus =
      statusFilter === "all" ||
      (statusFilter === "normal" && !car.isOverspeed) ||
      (statusFilter === "overspeed" && car.isOverspeed);
    return matchesSearch && matchesStatus;
  });

  console.log("Filtered cars:", filteredCars.length);

  tbody.innerHTML = "";

  if (filteredCars.length === 0) {
    tbody.innerHTML = `
      <tr>
        <td colspan="6" style="text-align: center; padding: 2rem; color: #6b7280;">
          <i class="fas fa-inbox" style="font-size: 2rem; margin-bottom: 0.5rem;"></i>
          <p>Không tìm thấy xe phù hợp</p>
        </td>
      </tr>
    `;
    return;
  }

  filteredCars.forEach((car) => {
    const tr = document.createElement("tr");
    tr.className = "car-row";
    tr.dataset.id = car.id;

    // Format date
    const dateStr = new Date(car.lastUpdate).toLocaleString("vi-VN");

    tr.innerHTML = `
      <td>${car.dbId}</td>
      <td><strong>${car.plate}</strong></td>
      <td><strong>${car.speed} km/h</strong></td>
      <td style="font-size: 0.85em;">${dateStr}</td>
      <td><span class="${
        car.isOverspeed ? "status-overspeed" : "status-normal"
      }">
        ${car.isOverspeed ? "Vượt tốc độ" : "Bình thường"}
      </span></td>
      <td>
        ${
          car.imagePath
            ? `<button class="btn btn-sm" onclick="viewImage('${car.imagePath}')" title="Xem ảnh" style="background: #10b981; color: white;"><i class="fas fa-image"></i></button>`
            : `<span style="color: #9ca3af; font-size: 0.875rem;">Không có ảnh</span>`
        }
      </td>
    `;
    tbody.appendChild(tr);
  });
}

// Check for new speeding violations and show popup
function checkForNewSpeedingViolations(previousCars, currentCars) {
  const newViolations = [];

  currentCars.forEach((currentCar) => {
    // Check if this is a new car or existing car with new violation
    const previousCar = previousCars.find((c) => c.dbId === currentCar.dbId);

    if (currentCar.isOverspeed) {
      // New car with violation
      if (!previousCar) {
        newViolations.push(currentCar);
      }
      // Existing car that just started violating
      else if (!previousCar.isOverspeed) {
        newViolations.push(currentCar);
      }
    }
  });

  // Show popup for each new violation
  newViolations.forEach((car) => {
    showSpeedingViolationPopup(car);
    playNotificationSound();
  });
}

// Show modern toast notification for speeding violation
function showSpeedingViolationPopup(car) {
  const popup = document.createElement("div");
  popup.className = "violation-popup";
  popup.innerHTML = `
    <div class="violation-popup-content">
      <div class="violation-popup-header">
        <i class="fas fa-exclamation-triangle"></i>
        <h3>CẢNH BÁO VI PHẠM TỐC ĐỘ!</h3>
      </div>
      <div class="violation-popup-body">
        <div class="violation-info">
          <div class="info-row">
            <span class="label"><i class="fas fa-car"></i> Biển số:</span>
            <span class="value">${car.plate}</span>
          </div>
          <div class="info-row">
            <span class="label"><i class="fas fa-tachometer-alt"></i> Tốc độ:</span>
            <span class="value speed-value">${car.speed} km/h</span>
          </div>
          <div class="info-row">
            <span class="label"><i class="fas fa-clock"></i> Thời gian:</span>
            <span class="value">${new Date(car.lastUpdate).toLocaleString(
              "vi-VN"
            )}</span>
          </div>
        </div>
        ${
          car.imagePath && car.imagePath !== "Unknown"
            ? `
          <div class="violation-image">
            <img src="${car.imagePath}" alt="Vi phạm" />
          </div>
        `
            : ""
        }
      </div>
      <div class="violation-popup-footer">
        <button class="btn-view-detail" onclick="viewCarDetail('${car.id}')">
          <i class="fas fa-eye"></i> Xem chi tiết
        </button>
        <button class="btn-close-popup" onclick="this.closest('.violation-popup').remove()">
          <i class="fas fa-times"></i> Đóng
        </button>
      </div>
    </div>
  `;

  document.body.appendChild(popup);

  // Animate in ngay lập tức
  requestAnimationFrame(() => popup.classList.add("show"));

  // Auto remove after 12 seconds
  setTimeout(() => {
    popup.classList.remove("show");
    setTimeout(() => popup.remove(), 300);
  }, 12000);
}

// Play notification sound
function playNotificationSound() {
  try {
    const audio = new Audio(
      "data:audio/wav;base64,UklGRnoGAABXQVZFZm10IBAAAAABAAEAQB8AAEAfAAABAAgAZGF0YQoGAACBhYqFbF1fdJivrJBhNjVgodDbq2EcBj+a2/LDciUFLIHO8tiJNwgZaLvt559NEAxQp+PwtmMcBjiR1/LMeSwFJHfH8N2QQAoUXrTp66hVFApGn+DyvmwhBTGH0fPTgjMGHm7A7+OZRQ0PVqzn77NeGA0/nNzyym8mBS6AzvLZiTYJGmi+7OWcTgwNUKfk77RiHAU3kdXyzHktBSV3xfDdkT8KFF+06+ynVRUKRqDg8r1rIAQxh9H0z4IyBiJuvO/jmkQOD1as5+2zXxkNP53d8shoJQQrgc3w14k3CRlqvu3mm04NEk+o5e60YRsFN5LU8s16LAUleMPu4JE/ChRftOrtn1cVCkaf4PKzah0FMYjR9M97MAUibb/v4ppFDg9Wreftsl4YDT+e3PKzXxoKKoLO89CKPAYZZ77s5ppODRJQqOTutGEbBTeX1PLMey0FJXnD7uCRPwoUX7Tq7Z9XFQpGn+Dxs2odBTGI0fTPey8FIm2/7+KaSQ4PVq3n7bJeGA0/nt3ys18aCimDzPPRijwHGWe+7OWcTQ0SUank8LVgGwU2ltXyzXwrBiV5w+7fkj0KFF+06+2eSBUKRqDi8bRqHQYwiNH0z3swBiBvv+7imkgNEFes5+yzXRgOP6Dc8rNfGgophM3z0Ik8BhlpvuzmmlAMEVKo5fC1XxwGN5bU8s18KwYlecPu35I+ChVftuvtmkcVCkeh4vCzaR0GMYjP88+DMQUhb7/v35pHDRFYrOfutFwYDT+g3PKyXhoKKYXM89CIPAcZaL/u5ZpQDBFSqeXxtV8bBjeW1fLPfiwFJHjG7t+SPwoVYLTt7JlHFQpHouLytGkdBjGHzvPPgzEEIW/A7+CaSA0RWK3n7rNcGQ0/n93xsl0aCimGyvPRhzsHGWe+7eWdTw0SUqnl8bVfGgY3ltXy0HwrBCR5xvDfkT0KFWCy7e2YRxUJSKLi8bNpHAQxiM7yz4MxBCBwwO/gmEgMEViu5++zXRgNP53d8rNeGgkoh8rz0oc7BxlnvezmnlAOElGo5fC0XxsHOJXV8tB8KwQkd8bw4JE9ChVfsO3tl0gVCkii4fCyaxsEMofO8s6EMQQgcMDu4JhIDRBYr+jvtFwZDT+d3fGzXRsKKIjK89KHPAYZZ77r5p1QDhFRp+XwtWAbBziW1fLQfCwGI3jG8N+RPQoUXrLs7pdIFglHouLwsmsaBDKHzvPOhDEEH3DC7+GYRw0PWrDo7bVeGQ0+nt3xs14aCiiIyvTShzsGGme/6+adUA0SUajk8LRgGwc4ltXy0HwtBCR4x+/ekD0KFF6y7O6WRxUJR6Lh8LNqGgQyh87zzIQxBR9wwu/hmkYNEFqw6O21XhoNPp7d8bNeGgkoh8v00Ya7CBppv+vnnVENEVCo5PC0YRsFOJbV8s98LQUjesfv35A9CxVesuzrmkgVCUii4PGzaRsEMojQ8s2DMgUfcMHu4ppIDRBbrujstWAbDT2d3vKzXhsJKIfM9NGGOgYaaL/r551QDRFQP+TwtGIbBTeU1fHOfC0GJHLI7+CRPwsUXrHt7ZlHFwpIouLxsmkbBDGIzvLOhDAEIG/A7+OZSQ0QWq7o7LRfGg09nd7xsl4aCiiHzPTRhjsGGmi/7OedUQ4RUKjl8LVhGgY3lNXxzXssBCRyyO/gkT8KFV+x7e2ZSBcKSKLi8bNpGwQxiM7yzoQxAyBvwO/jmUkNEFuv6O20XxsOPZ3e8bJeGgooicv00IQ7BhpowO3mnEsNEVCo5fC1YRsGNpTV8c18LAQjcsjv4ZI/ChVfsO3smEkUCkig4vGyahoFMYnO8s6EMAQ="
    );
    audio.volume = 0.3;
    audio.play().catch(() => {});
  } catch (e) {
    // Silently fail if audio doesn't work
  }
}

// View car detail from popup
function viewCarDetail(carId) {
  selectedCarId = carId;
  showCarDetailModal(carId);
  // Close all popups
  document.querySelectorAll(".violation-popup").forEach((p) => p.remove());
}

// Enhanced notification system
async function renderNotifications() {
  const violations = await fetchRecentViolations();
  const notificationList = document.getElementById("notificationList");
  const noNotifications = document.getElementById("noNotifications");

  // Tạo notifications từ vi phạm gần đây
  notifications = violations.map((v) => ({
    id: v.id,
    carId: `VEH${v.id}`,
    type: "overspeed",
    message: `Xe ${v.license_plate} đã vượt tốc độ: ${v.speed} km/h`,
    time: new Date(v.date),
    read: false,
  }));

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

// View image in modal
function viewImage(imagePath) {
  if (
    !imagePath ||
    imagePath === "Unknown" ||
    imagePath === "GitHub_Error" ||
    imagePath === "Upload_Failed"
  ) {
    alert("Không có ảnh để hiển thị");
    return;
  }

  // Tạo modal để hiển thị ảnh
  const modal = document.createElement("div");
  modal.style.cssText = `
    position: fixed;
    top: 0;
    left: 0;
    width: 100%;
    height: 100%;
    background: rgba(0, 0, 0, 0.9);
    z-index: 10000;
    display: flex;
    align-items: center;
    justify-content: center;
    cursor: pointer;
  `;

  const img = document.createElement("img");
  img.src = imagePath;
  img.style.cssText = `
    max-width: 90%;
    max-height: 90%;
    border-radius: 8px;
    box-shadow: 0 4px 20px rgba(0, 0, 0, 0.5);
  `;

  const closeBtn = document.createElement("button");
  closeBtn.innerHTML = '<i class="fas fa-times"></i>';
  closeBtn.style.cssText = `
    position: absolute;
    top: 20px;
    right: 20px;
    background: white;
    border: none;
    width: 40px;
    height: 40px;
    border-radius: 50%;
    cursor: pointer;
    font-size: 20px;
    color: #333;
    box-shadow: 0 2px 10px rgba(0, 0, 0, 0.3);
  `;

  modal.appendChild(img);
  modal.appendChild(closeBtn);
  document.body.appendChild(modal);

  // Close modal on click
  modal.addEventListener("click", () => {
    document.body.removeChild(modal);
  });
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
  const mapContainer = document.getElementById("map");
  if (!mapContainer) {
    console.warn("Map container not found");
    return;
  }

  if (!map) {
    try {
      map = L.map("map").setView([21.0285, 105.8542], 14);
      L.tileLayer("https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png", {
        attribution: "© OpenStreetMap contributors",
        maxZoom: 19,
      }).addTo(map);
      console.log("✓ Map initialized");
    } catch (error) {
      console.error("✗ Map initialization failed:", error);
      return;
    }
  }

  // Force map to recalculate size
  setTimeout(() => {
    if (map) {
      map.invalidateSize();
    }
  }, 100);

  Object.values(markers).forEach((m) => map.removeLayer(m));
  markers = {};

  cars.forEach((car) => {
    const icon = L.divIcon({
      className: "custom-marker",
      html: `<div class="marker-content ${
        car.isOverspeed ? "overspeed" : "normal"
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
        Trạng thái: ${car.isOverspeed ? "Vượt tốc độ" : "Bình thường"}<br>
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

// Data refresh - fetch new data from database
async function refreshData() {
  await fetchVehicles();
  await updateStatsCards();
}

// Car selection
function selectCar(carId) {
  selectedCarId = carId;

  // Show modal instead of navigating to chart section
  showCarDetailModal(carId);

  // Highlight table row
  document.querySelectorAll(".car-row").forEach((row) => {
    row.classList.toggle("selected", row.dataset.id === carId);
  });
}

// Show car detail modal with tabs
let currentCarId = null; // Track current car ID for PDF export

function showCarDetailModal(carId) {
  currentCarId = carId; // Store car ID
  const car = cars.find((c) => c.id === carId);
  if (!car) return;

  const modal = document.getElementById("carDetailModal");
  modal.classList.add("show");

  // Update modal title
  document.getElementById("modalCarPlate").textContent = car.plate;

  // Tab 1: General Info
  document.getElementById("detailPlate").textContent = car.plate;
  document.getElementById("detailSpeed").innerHTML = `<strong style="color: ${
    car.isOverspeed ? "var(--danger-color)" : "var(--success-color)"
  };">${car.speed} km/h</strong>`;
  document.getElementById("detailLastUpdate").textContent = new Date(
    car.lastUpdate
  ).toLocaleString("vi-VN");
  document.getElementById("detailStatus").innerHTML = `<span class="${
    car.isOverspeed ? "status-overspeed" : "status-normal"
  }">${car.isOverspeed ? "Vượt tốc độ" : "Bình thường"}</span>`;

  // Tab 2: Image
  const imageContainer = document.getElementById("detailImageContainer");
  if (car.imagePath) {
    imageContainer.innerHTML = `<img src="${car.imagePath}" alt="Hình ảnh xe ${car.plate}" onerror="this.parentElement.innerHTML='<div class=\\'no-image\\'><i class=\\'fas fa-image\\'></i><p>Không thể tải hình ảnh</p></div>'">`;
  } else {
    imageContainer.innerHTML =
      '<div class="no-image"><i class="fas fa-image"></i><p>Chưa có hình ảnh vi phạm</p></div>';
  }
}

// Close modal
function hideCarDetailModal() {
  const modal = document.getElementById("carDetailModal");
  modal.classList.remove("show");

  // Reset to first tab
  document
    .querySelectorAll(".tab-btn")
    .forEach((btn) => btn.classList.remove("active"));
  document
    .querySelectorAll(".tab-content")
    .forEach((content) => content.classList.remove("active"));
  document
    .querySelector(".tab-btn[data-tab='general']")
    .classList.add("active");
  document.getElementById("tab-general").classList.add("active");
}

// Helper function to remove Vietnamese accents
function removeVietnameseAccents(str) {
  return str
    .normalize("NFD")
    .replace(/[\u0300-\u036f]/g, "")
    .replace(/đ/g, "d")
    .replace(/Đ/g, "D");
}

// Export car detail to PDF
function exportCarDetailToPDF(carId) {
  const car = cars.find((c) => c.id === carId);
  if (!car) return;

  const { jsPDF } = window.jspdf;
  const doc = new jsPDF();

  // Add title
  doc.setFontSize(20);
  doc.text("Chi tiet xe", 105, 20, { align: "center" });

  // Add date
  doc.setFontSize(10);
  doc.text(`Ngay xuat: ${new Date().toLocaleString("vi-VN")}`, 105, 28, {
    align: "center",
  });

  // Add car details
  doc.setFontSize(12);
  let yPos = 45;

  doc.setFont(undefined, "bold");
  doc.text("Bien so xe:", 20, yPos);
  doc.setFont(undefined, "normal");
  doc.text(car.plate, 70, yPos);
  yPos += 10;

  doc.setFont(undefined, "bold");
  doc.text("Toc do:", 20, yPos);
  doc.setFont(undefined, "normal");
  doc.text(`${car.speed} km/h`, 70, yPos);
  yPos += 10;

  doc.setFont(undefined, "bold");
  doc.text("Thoi gian cap nhat:", 20, yPos);
  doc.setFont(undefined, "normal");
  doc.text(new Date(car.lastUpdate).toLocaleString("vi-VN"), 70, yPos);
  yPos += 10;

  doc.setFont(undefined, "bold");
  doc.text("Trang thai:", 20, yPos);
  doc.setFont(undefined, "normal");
  const status = car.isOverspeed ? "Vuot toc do" : "Binh thuong";
  doc.setTextColor(car.isOverspeed ? 255 : 0, car.isOverspeed ? 0 : 128, 0);
  doc.text(status, 70, yPos);
  doc.setTextColor(0, 0, 0);
  yPos += 15;

  // Add image if available
  if (car.imagePath) {
    doc.setFont(undefined, "bold");
    doc.text("Hinh anh vi pham:", 20, yPos);
    yPos += 10;

    try {
      // Load image and add to PDF
      const img = new Image();
      img.crossOrigin = "Anonymous";
      img.onload = function () {
        const canvas = document.createElement("canvas");
        canvas.width = img.width;
        canvas.height = img.height;
        const ctx = canvas.getContext("2d");
        ctx.drawImage(img, 0, 0);

        const imgData = canvas.toDataURL("image/jpeg");
        const imgWidth = 170;
        const imgHeight = (img.height * imgWidth) / img.width;

        // Check if image fits on current page
        if (yPos + imgHeight > 280) {
          doc.addPage();
          yPos = 20;
        }

        doc.addImage(imgData, "JPEG", 20, yPos, imgWidth, imgHeight);

        // Save PDF
        doc.save(`Chi_tiet_xe_${car.plate.replace(/\s+/g, "_")}.pdf`);
      };
      img.onerror = function () {
        // If image fails to load, save PDF without image
        doc.setFont(undefined, "normal");
        doc.text("(Khong the tai hinh anh)", 20, yPos);
        doc.save(`Chi_tiet_xe_${car.plate.replace(/\s+/g, "_")}.pdf`);
      };
      img.src = car.imagePath;
    } catch (error) {
      console.error("Error loading image:", error);
      doc.setFont(undefined, "normal");
      doc.text("(Khong the tai hinh anh)", 20, yPos);
      doc.save(`Chi_tiet_xe_${car.plate.replace(/\s+/g, "_")}.pdf`);
    }
  } else {
    doc.setFont(undefined, "bold");
    doc.text("Hinh anh vi pham:", 20, yPos);
    doc.setFont(undefined, "normal");
    doc.text("Chua co hinh anh vi pham", 70, yPos);
    doc.save(`Chi_tiet_xe_${car.plate.replace(/\s+/g, "_")}.pdf`);
  }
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

// ================= ANALYTICS FUNCTIONS =================

let hourlyViolationsChart = null;

function renderHourlyViolationsChart() {
  const canvas = document.getElementById("hourlyViolationsChart");
  if (!canvas) {
    console.warn("hourlyViolationsChart canvas not found");
    return;
  }

  // Group violations by hour slots
  const hourSlots = {};
  for (let h = 0; h < 24; h++) {
    const hourLabel = `${h.toString().padStart(2, "0")}h-${(h + 1)
      .toString()
      .padStart(2, "0")}h`;
    hourSlots[hourLabel] = 0;
  }

  // Count violations in each hour slot
  cars.forEach((car) => {
    if (car.isOverspeed && car.lastUpdate) {
      const date = new Date(car.lastUpdate);
      const hour = date.getHours();
      const hourLabel = `${hour.toString().padStart(2, "0")}h-${(hour + 1)
        .toString()
        .padStart(2, "0")}h`;
      if (hourSlots[hourLabel] !== undefined) {
        hourSlots[hourLabel]++;
      }
    }
  });

  const labels = Object.keys(hourSlots);
  const data = Object.values(hourSlots);

  // Destroy existing chart if exists
  if (hourlyViolationsChart) {
    hourlyViolationsChart.destroy();
  }

  const ctx = canvas.getContext("2d");
  hourlyViolationsChart = new Chart(ctx, {
    type: "bar",
    data: {
      labels: labels,
      datasets: [
        {
          label: "Số vụ vi phạm",
          data: data,
          backgroundColor: "rgba(239, 68, 68, 0.7)",
          borderColor: "rgba(239, 68, 68, 1)",
          borderWidth: 2,
          borderRadius: 6,
        },
      ],
    },
    options: {
      responsive: true,
      maintainAspectRatio: false,
      plugins: {
        legend: {
          display: true,
          position: "top",
        },
        tooltip: {
          backgroundColor: "rgba(0, 0, 0, 0.8)",
          padding: 12,
          titleFont: { size: 14 },
          bodyFont: { size: 13 },
          callbacks: {
            label: function (context) {
              return `Số vụ: ${context.parsed.y}`;
            },
          },
        },
      },
      scales: {
        y: {
          beginAtZero: true,
          ticks: {
            stepSize: 1,
            font: { size: 12 },
          },
          grid: {
            color: "rgba(0, 0, 0, 0.05)",
          },
        },
        x: {
          ticks: {
            font: { size: 11 },
            maxRotation: 45,
            minRotation: 45,
          },
          grid: {
            display: false,
          },
        },
      },
    },
  });

  console.log("✓ Hourly violations chart rendered");
}

// Enhanced event listeners
document.addEventListener("DOMContentLoaded", async () => {
  console.log("=== Dashboard Initializing ===");

  // Load saved dark mode preference
  const savedDarkMode = localStorage.getItem("darkMode") === "true";
  if (savedDarkMode) {
    toggleDarkMode();
  }

  // Initialize all components
  try {
    await initDashboard();
    renderCarTable();
    await renderNotifications();
    if (selectedCarId) {
      renderChart(selectedCarId);
    }
    renderMap();
    updateClock();
    console.log("✓ Dashboard initialized");
  } catch (error) {
    console.error("✗ Init failed:", error);
  }

  // Set up intervals
  setInterval(updateClock, 1000);

  // Auto refresh data every 5 seconds
  setInterval(async () => {
    await fetchVehicles();
    await updateStatsCards();
    renderCarTable();
    if (selectedCarId) {
      updateMapMarkers();
    }
  }, 5000);

  // Setup all event listeners
  setupAllEventListeners();

  // Render analytics charts
  renderHourlyViolationsChart();

  // Chatbot event listeners
  setupChatbot();
  setupSectionChatbot();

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
        if (item.dataset.section === "map") {
          if (map) {
            map.invalidateSize();
            console.log("Map resized");
          } else {
            console.log("Initializing map...");
            renderMap();
          }
        }
        if (item.dataset.section === "analytics") {
          renderHourlyViolationsChart();
        }
      }, 100);
    });
  });
});

// Centralized event listener setup
function setupAllEventListeners() {
  console.log("Setting up event listeners...");

  // Dark mode toggle
  const darkModeBtn = document.getElementById("darkModeToggle");
  if (darkModeBtn) {
    darkModeBtn.addEventListener("click", () => {
      console.log("Dark mode clicked");
      toggleDarkMode();
    });
    console.log("✓ Dark mode");
  } else {
    console.warn("✗ darkModeToggle not found");
  }

  // Refresh button
  const refreshBtn = document.getElementById("refreshData");
  if (refreshBtn) {
    refreshBtn.addEventListener("click", async () => {
      console.log("Refreshing...");
      await refreshData();
      renderCarTable();
      await renderNotifications();
      if (selectedCarId) renderChart(selectedCarId);
      renderMap();
    });
    console.log("✓ Refresh");
  }

  // Dashboard export buttons
  const exportDashboardPDFBtn = document.getElementById("exportDashboardPDF");
  if (exportDashboardPDFBtn) {
    exportDashboardPDFBtn.addEventListener("click", () => {
      console.log("Exporting dashboard to PDF...");
      exportDashboardToPDF();
    });
    console.log("✓ Export Dashboard PDF");
  }

  const exportDashboardCSVBtn = document.getElementById("exportDashboardCSV");
  if (exportDashboardCSVBtn) {
    exportDashboardCSVBtn.addEventListener("click", () => {
      console.log("Exporting dashboard to CSV...");
      exportDashboardToCSV();
    });
    console.log("✓ Export Dashboard CSV");
  }

  // Car List export buttons
  const exportCarListPDFBtn = document.getElementById("exportCarListPDF");
  if (exportCarListPDFBtn) {
    exportCarListPDFBtn.addEventListener("click", () => {
      console.log("Exporting car list to PDF...");
      exportCarListToPDF();
    });
    console.log("✓ Export Car List PDF");
  }

  const exportCarListCSVBtn = document.getElementById("exportCarListCSV");
  if (exportCarListCSVBtn) {
    exportCarListCSVBtn.addEventListener("click", () => {
      console.log("Exporting car list to CSV...");
      exportCarListToCSV();
    });
    console.log("✓ Export Car List CSV");
  }

  // Analytics export buttons
  const exportAnalyticsPDFBtn = document.getElementById("exportAnalyticsPDF");
  if (exportAnalyticsPDFBtn) {
    exportAnalyticsPDFBtn.addEventListener("click", () => {
      console.log("Exporting analytics to PDF...");
      exportAnalyticsToPDF();
    });
    console.log("✓ Export Analytics PDF");
  }

  const exportAnalyticsCSVBtn = document.getElementById("exportAnalyticsCSV");
  if (exportAnalyticsCSVBtn) {
    exportAnalyticsCSVBtn.addEventListener("click", () => {
      console.log("Exporting analytics to CSV...");
      exportAnalyticsToCSV();
    });
    console.log("✓ Export Analytics CSV");
  }

  // Clear notifications
  const clearBtn = document.getElementById("clearNotifications");
  if (clearBtn) {
    clearBtn.addEventListener("click", () => {
      console.log("Clearing notifications...");
      clearAllNotifications();
    });
    console.log("✓ Clear notifications");
  }

  // Search input
  const searchInput = document.getElementById("carSearch");
  if (searchInput) {
    searchInput.addEventListener("input", (e) => {
      console.log("Search:", e.target.value);
      renderCarTable();
    });
    console.log("✓ Search");
  }

  // Status filter
  const filterSelect = document.getElementById("statusFilter");
  if (filterSelect) {
    filterSelect.addEventListener("change", (e) => {
      console.log("Filter:", e.target.value);
      renderCarTable();
    });
    console.log("✓ Filter");
  }

  // Table clicks
  const table = document.querySelector("#car-table");
  if (table) {
    table.addEventListener("click", (e) => {
      const tr = e.target.closest("tr");
      if (tr && tr.dataset.id) {
        selectCar(tr.dataset.id);
      }
    });
    console.log("✓ Table");
  }

  // Map controls
  const centerMapBtn = document.getElementById("centerMap");
  if (centerMapBtn) {
    centerMapBtn.addEventListener("click", () => {
      if (map) {
        map.setView([21.0285, 105.8542], 14);
        console.log("Map centered");
      }
    });
    console.log("✓ Center map");
  }

  const fullscreenMapBtn = document.getElementById("fullscreenMap");
  if (fullscreenMapBtn) {
    fullscreenMapBtn.addEventListener("click", () => {
      const mapContainer = document.getElementById("map");
      if (mapContainer) {
        if (mapContainer.requestFullscreen) {
          mapContainer.requestFullscreen();
        }
        setTimeout(() => map?.invalidateSize(), 100);
      }
    });
    console.log("✓ Fullscreen map");
  }

  // Modal controls
  const closeModalBtn = document.getElementById("closeModalBtn");
  const closeModalButton = document.getElementById("closeCarDetailModal");
  const modal = document.getElementById("carDetailModal");
  const exportCarDetailBtn = document.getElementById("exportCarDetailPDF");

  if (exportCarDetailBtn) {
    exportCarDetailBtn.addEventListener("click", () => {
      if (currentCarId !== null) {
        console.log("Exporting car detail to PDF...");
        exportCarDetailToPDF(currentCarId);
      }
    });
    console.log("✓ Export Car Detail PDF");
  }

  if (closeModalBtn) {
    closeModalBtn.addEventListener("click", () => {
      hideCarDetailModal();
    });
  }

  if (closeModalButton) {
    closeModalButton.addEventListener("click", () => {
      hideCarDetailModal();
    });
  }

  // Close modal on background click
  if (modal) {
    modal.addEventListener("click", (e) => {
      if (e.target === modal) {
        hideCarDetailModal();
      }
    });
  }

  // Tab switching
  const tabBtns = document.querySelectorAll(".tab-btn");
  tabBtns.forEach((btn) => {
    btn.addEventListener("click", () => {
      const tabName = btn.dataset.tab;

      // Remove active class from all tabs
      tabBtns.forEach((b) => b.classList.remove("active"));
      document.querySelectorAll(".tab-content").forEach((content) => {
        content.classList.remove("active");
      });

      // Add active class to clicked tab
      btn.classList.add("active");
      document.getElementById(`tab-${tabName}`).classList.add("active");
    });
  });

  console.log("✓ Modal and tabs setup");
}

// ================= CHATBOT FUNCTIONS =================

// Setup chatbot widget (floating button)
function setupChatbot() {
  const toggleBtn = document.getElementById("chatToggleBtn");
  const closeBtn = document.getElementById("chatCloseBtn");
  const chatWindow = document.getElementById("chatWindow");
  const chatInput = document.getElementById("chatWidgetInput");
  const sendBtn = document.getElementById("chatWidgetSendBtn");

  if (!toggleBtn || !chatWindow) return;

  // Toggle chat window
  toggleBtn.addEventListener("click", () => {
    const isVisible = chatWindow.style.display !== "none";
    chatWindow.style.display = isVisible ? "none" : "flex";
  });

  // Close chat window
  closeBtn?.addEventListener("click", () => {
    chatWindow.style.display = "none";
  });

  // Send on button click
  sendBtn?.addEventListener("click", () => sendChatMessageWidget());

  // Send on Enter key
  chatInput?.addEventListener("keypress", (e) => {
    if (e.key === "Enter") {
      sendChatMessageWidget();
    }
  });
}

// Setup section chatbot (sidebar tab)
function setupSectionChatbot() {
  const sendBtn = document.getElementById("sendChatBtn");
  const chatInput = document.getElementById("chatInput");

  if (!sendBtn || !chatInput) return;

  // Send on button click
  sendBtn.addEventListener("click", () => sendChatMessageSection());

  // Send on Enter key
  chatInput.addEventListener("keypress", (e) => {
    if (e.key === "Enter") {
      sendChatMessageSection();
    }
  });
}

// Send message from widget
async function sendChatMessageWidget() {
  const chatInput = document.getElementById("chatWidgetInput");
  const chatBox = document.getElementById("chatWindowBody");
  const message = chatInput.value.trim();

  if (!message) return;

  // Add user message to chat
  addMessageToChatWidget("user", message);
  chatInput.value = "";

  // Show typing indicator
  const typingId = addTypingIndicatorWidget();

  try {
    // Call chatbot API với timeout 60 giây
    const controller = new AbortController();
    const timeoutId = setTimeout(() => controller.abort(), 60000);

    const response = await fetch(`${CHATBOT_API_URL}/api/chatbot`, {
      method: "POST",
      headers: {
        "Content-Type": "application/json",
      },
      body: JSON.stringify({ message }),
      signal: controller.signal,
    });

    clearTimeout(timeoutId);

    if (!response.ok) {
      throw new Error("Chatbot API error");
    }

    const data = await response.json();
    removeTypingIndicatorWidget(typingId);

    if (data.status === "success") {
      addMessageToChatWidget("bot", data.response);
    } else {
      addMessageToChatWidget("bot", "Xin lỗi, tôi gặp lỗi khi xử lý yêu cầu.");
    }
  } catch (error) {
    removeTypingIndicatorWidget(typingId);
    if (error.name === "AbortError") {
      addMessageToChatWidget(
        "bot",
        "⏱️ Yêu cầu hết thời gian. Vui lòng thử lại."
      );
    } else {
      addMessageToChatWidget(
        "bot",
        "❌ Không thể kết nối với chatbot. Vui lòng thử lại sau."
      );
    }
    console.error("Chatbot error:", error);
  }
}

// Send message from section
async function sendChatMessageSection() {
  const chatInput = document.getElementById("chatInput");
  const chatBox = document.getElementById("chatBox");
  const message = chatInput.value.trim();

  if (!message) return;

  // Add user message to chat
  addMessageToChatSection("user", message);
  chatInput.value = "";

  // Show typing indicator
  const typingId = addTypingIndicatorSection();

  try {
    const controller = new AbortController();
    const timeoutId = setTimeout(() => controller.abort(), 60000);

    const response = await fetch(`${CHATBOT_API_URL}/api/chatbot`, {
      method: "POST",
      headers: {
        "Content-Type": "application/json",
      },
      body: JSON.stringify({ message }),
      signal: controller.signal,
    });

    clearTimeout(timeoutId);

    if (!response.ok) {
      throw new Error("Chatbot API error");
    }

    const data = await response.json();
    removeTypingIndicatorSection(typingId);

    if (data.status === "success") {
      addMessageToChatSection("bot", data.response);
    } else {
      addMessageToChatSection("bot", "Xin lỗi, tôi gặp lỗi khi xử lý yêu cầu.");
    }
  } catch (error) {
    removeTypingIndicatorSection(typingId);
    if (error.name === "AbortError") {
      addMessageToChatSection(
        "bot",
        "⏱️ Yêu cầu hết thời gian. Vui lòng thử lại."
      );
    } else {
      addMessageToChatSection(
        "bot",
        "❌ Không thể kết nối với chatbot. Vui lòng thử lại sau."
      );
    }
    console.error("Chatbot error:", error);
  }
}

// Add message to widget chatbox
function addMessageToChatWidget(type, text) {
  const chatBox = document.getElementById("chatWindowBody");
  if (!chatBox) return;

  const messageDiv = document.createElement("div");
  messageDiv.className = `chat-message ${type}-message`;

  const avatar = document.createElement("div");
  avatar.className = "message-avatar";
  avatar.innerHTML =
    type === "bot"
      ? '<i class="fas fa-robot"></i>'
      : '<i class="fas fa-user"></i>';

  const content = document.createElement("div");
  content.className = "message-content";

  // Convert markdown-style bold to HTML
  const formattedText = text.replace(/\*\*(.*?)\*\*/g, "<strong>$1</strong>");
  content.innerHTML = formattedText.replace(/\n/g, "<br>");

  messageDiv.appendChild(avatar);
  messageDiv.appendChild(content);
  chatBox.appendChild(messageDiv);

  // Scroll to bottom
  chatBox.scrollTop = chatBox.scrollHeight;
}

// Widget typing indicators
function addTypingIndicatorWidget() {
  const chatBox = document.getElementById("chatWindowBody");
  if (!chatBox) return null;

  const typingDiv = document.createElement("div");
  typingDiv.className = "chat-message bot-message typing-indicator";
  typingDiv.id = "typing-widget-" + Date.now();

  typingDiv.innerHTML = `
    <div class="message-avatar">
      <i class="fas fa-robot"></i>
    </div>
    <div class="message-content">
      <p>Đang suy nghĩ...</p>
    </div>
  `;

  chatBox.appendChild(typingDiv);
  chatBox.scrollTop = chatBox.scrollHeight;

  return typingDiv.id;
}

function removeTypingIndicatorWidget(id) {
  const indicator = document.getElementById(id);
  if (indicator) {
    indicator.remove();
  }
}

// Section chatbot functions
function addMessageToChatSection(type, text) {
  const chatBox = document.getElementById("chatBox");
  if (!chatBox) return;

  const messageDiv = document.createElement("div");
  messageDiv.className = `chat-message ${type}-message`;

  const avatar = document.createElement("div");
  avatar.className = "message-avatar";
  avatar.innerHTML =
    type === "bot"
      ? '<i class="fas fa-robot"></i>'
      : '<i class="fas fa-user"></i>';

  const content = document.createElement("div");
  content.className = "message-content";

  // Convert markdown-style bold to HTML
  const formattedText = text.replace(/\*\*(.*?)\*\*/g, "<strong>$1</strong>");
  content.innerHTML = formattedText.replace(/\n/g, "<br>");

  messageDiv.appendChild(avatar);
  messageDiv.appendChild(content);
  chatBox.appendChild(messageDiv);

  // Scroll to bottom
  chatBox.scrollTop = chatBox.scrollHeight;
}

function addTypingIndicatorSection() {
  const chatBox = document.getElementById("chatBox");
  if (!chatBox) return null;

  const typingDiv = document.createElement("div");
  typingDiv.className = "chat-message bot-message typing-indicator";
  typingDiv.id = "typing-section-" + Date.now();

  typingDiv.innerHTML = `
    <div class="message-avatar">
      <i class="fas fa-robot"></i>
    </div>
    <div class="message-content">
      <p>Đang suy nghĩ...</p>
    </div>
  `;

  chatBox.appendChild(typingDiv);
  chatBox.scrollTop = chatBox.scrollHeight;

  return typingDiv.id;
}

function removeTypingIndicatorSection(id) {
  const indicator = document.getElementById(id);
  if (indicator) {
    indicator.remove();
  }
}

function addTypingIndicator() {
  const chatBox = document.getElementById("chatWindowBody");
  if (!chatBox) return null;

  const typingDiv = document.createElement("div");
  typingDiv.className = "chat-message bot-message typing-indicator";
  typingDiv.id = "typing-" + Date.now();

  typingDiv.innerHTML = `
    <div class="message-avatar">
      <i class="fas fa-robot"></i>
    </div>
    <div class="message-content">
      <p>Đang suy nghĩ...</p>
    </div>
  `;

  chatBox.appendChild(typingDiv);
  chatBox.scrollTop = chatBox.scrollHeight;

  return typingDiv.id;
}

function removeTypingIndicator(id) {
  const indicator = document.getElementById(id);
  if (indicator) {
    indicator.remove();
  }
}

// Global functions for HTML onclick handlers
window.selectCar = selectCar;
window.removeNotification = removeNotification;

// ================= EXPORT FUNCTIONS =================

// Export Dashboard to PDF
function exportDashboardToPDF() {
  const { jsPDF } = window.jspdf;
  const doc = new jsPDF();

  // Add Vietnamese font support (using default for now)
  doc.setFont("helvetica");

  // Title
  doc.setFontSize(18);
  doc.text("DASHBOARD TONG QUAN", 105, 20, { align: "center" });

  // Date
  doc.setFontSize(10);
  const now = new Date().toLocaleString("vi-VN");
  doc.text(`Thoi gian xuat: ${now}`, 105, 30, { align: "center" });

  // Statistics
  doc.setFontSize(14);
  doc.text("THONG KE", 20, 45);

  const stats = [
    ["Tong so xe", document.getElementById("totalCars")?.innerText || "0"],
    [
      "Xe vuot toc do",
      document.getElementById("overspeedCars")?.innerText || "0",
    ],
    ["Toc do TB (km/h)", document.getElementById("avgSpeed")?.innerText || "0"],
    [
      "Cap nhat cuoi",
      document.getElementById("lastUpdate")?.innerText || "--:--",
    ],
  ];

  doc.autoTable({
    startY: 50,
    head: [["Thong so", "Gia tri"]],
    body: stats,
    theme: "grid",
    headStyles: { fillColor: [59, 130, 246] },
  });

  // Recent vehicles
  doc.setFontSize(14);
  doc.text("DANH SACH XE MOI NHAT", 20, doc.lastAutoTable.finalY + 15);

  const tableData = cars
    .slice(0, 10)
    .map((car) => [
      car.plate,
      car.speed.toFixed(1),
      car.isOverspeed ? "Vuot toc do" : "Binh thuong",
      new Date(car.lastUpdate).toLocaleString("vi-VN"),
    ]);

  doc.autoTable({
    startY: doc.lastAutoTable.finalY + 20,
    head: [["Bien so", "Toc do (km/h)", "Trang thai", "Thoi gian"]],
    body: tableData,
    theme: "striped",
    headStyles: { fillColor: [59, 130, 246] },
  });

  // Save
  doc.save(`Dashboard_${Date.now()}.pdf`);
}

// Export Dashboard to CSV
function exportDashboardToCSV() {
  const stats = `THONG KE TONG QUAN
Thoi gian xuat,${new Date().toLocaleString("vi-VN")}

Thong so,Gia tri
Tong so xe,${document.getElementById("totalCars")?.innerText || "0"}
Xe vuot toc do,${document.getElementById("overspeedCars")?.innerText || "0"}
Toc do TB (km/h),${document.getElementById("avgSpeed")?.innerText || "0"}
Cap nhat cuoi,${document.getElementById("lastUpdate")?.innerText || "--:--"}

DANH SACH XE MOI NHAT
Bien so,Toc do (km/h),Trang thai,Thoi gian
`;

  const csvData = cars
    .slice(0, 10)
    .map(
      (car) =>
        `${car.plate},${car.speed.toFixed(1)},${
          car.isOverspeed ? "Vuot toc do" : "Binh thuong"
        },${new Date(car.lastUpdate).toLocaleString("vi-VN")}`
    )
    .join("\n");

  const fullCSV = stats + csvData;

  const blob = new Blob(["\uFEFF" + fullCSV], {
    type: "text/csv;charset=utf-8;",
  });
  const link = document.createElement("a");
  link.href = URL.createObjectURL(blob);
  link.download = `Dashboard_${Date.now()}.csv`;
  link.click();
}

// Export Car List to PDF
function exportCarListToPDF() {
  const { jsPDF } = window.jspdf;
  const doc = new jsPDF();

  // Get filtered data
  const searchTerm =
    document.getElementById("carSearch")?.value.toLowerCase() || "";
  const statusFilter = document.getElementById("statusFilter")?.value || "all";

  const filteredCars = cars.filter((car) => {
    const matchSearch =
      car.plate.toLowerCase().includes(searchTerm) ||
      car.driver.toLowerCase().includes(searchTerm);
    const matchStatus =
      statusFilter === "all" ||
      (statusFilter === "overspeed" && car.isOverspeed) ||
      (statusFilter === "normal" && !car.isOverspeed);
    return matchSearch && matchStatus;
  });

  // Title
  doc.setFontSize(18);
  doc.text("DANH SACH XE", 105, 20, { align: "center" });

  // Date
  doc.setFontSize(10);
  doc.text(`Thoi gian xuat: ${new Date().toLocaleString("vi-VN")}`, 105, 30, {
    align: "center",
  });
  doc.text(`Tong so: ${filteredCars.length} xe`, 105, 36, { align: "center" });

  // Table
  const tableData = filteredCars.map((car, index) => [
    index + 1,
    car.plate,
    car.speed.toFixed(1),
    car.isOverspeed ? "Vuot" : "Binh thuong",
    new Date(car.lastUpdate).toLocaleString("vi-VN", {
      day: "2-digit",
      month: "2-digit",
      year: "numeric",
      hour: "2-digit",
      minute: "2-digit",
    }),
  ]);

  doc.autoTable({
    startY: 45,
    head: [["#", "Bien so", "Toc do", "Trang thai", "Thoi gian"]],
    body: tableData,
    theme: "striped",
    headStyles: { fillColor: [59, 130, 246] },
    styles: { fontSize: 8 },
    columnStyles: {
      0: { cellWidth: 10 },
      1: { cellWidth: 40 },
      2: { cellWidth: 25 },
      3: { cellWidth: 30 },
      4: { cellWidth: 50 },
    },
  });

  doc.save(`CarList_${Date.now()}.pdf`);
}

// Export Car List to CSV
function exportCarListToCSV() {
  const searchTerm =
    document.getElementById("carSearch")?.value.toLowerCase() || "";
  const statusFilter = document.getElementById("statusFilter")?.value || "all";

  const filteredCars = cars.filter((car) => {
    const matchSearch =
      car.plate.toLowerCase().includes(searchTerm) ||
      car.driver.toLowerCase().includes(searchTerm);
    const matchStatus =
      statusFilter === "all" ||
      (statusFilter === "overspeed" && car.isOverspeed) ||
      (statusFilter === "normal" && !car.isOverspeed);
    return matchSearch && matchStatus;
  });

  let csv = `DANH SACH XE
Thoi gian xuat,${new Date().toLocaleString("vi-VN")}
Tong so,${filteredCars.length} xe

STT,Bien so,Toc do (km/h),Trang thai,Thoi gian
`;

  filteredCars.forEach((car, index) => {
    csv += `${index + 1},${car.plate},${car.speed.toFixed(1)},${
      car.isOverspeed ? "Vuot toc do" : "Binh thuong"
    },${new Date(car.lastUpdate).toLocaleString("vi-VN")}\n`;
  });

  const blob = new Blob(["\uFEFF" + csv], { type: "text/csv;charset=utf-8;" });
  const link = document.createElement("a");
  link.href = URL.createObjectURL(blob);
  link.download = `CarList_${Date.now()}.csv`;
  link.click();
}

// Export Analytics to PDF
async function exportAnalyticsToPDF() {
  const { jsPDF } = window.jspdf;
  const doc = new jsPDF();

  // Title
  doc.setFontSize(18);
  doc.text("PHAN TICH VI PHAM", 105, 20, { align: "center" });

  // Date
  doc.setFontSize(10);
  doc.text(`Thoi gian xuat: ${new Date().toLocaleString("vi-VN")}`, 105, 30, {
    align: "center",
  });

  // Get violations data
  const violations = await fetchRecentViolations();

  // Group by hour
  const hourlyData = new Array(24).fill(0);
  violations.forEach((v) => {
    const hour = new Date(v.date).getHours();
    hourlyData[hour]++;
  });

  // Create hourly table
  doc.setFontSize(14);
  doc.text("VI PHAM THEO GIO", 20, 45);

  const tableData = hourlyData.map((count, hour) => [
    `${String(hour).padStart(2, "0")}:00 - ${String(hour + 1).padStart(
      2,
      "0"
    )}:00`,
    count.toString(),
  ]);

  doc.autoTable({
    startY: 50,
    head: [["Khung gio", "So luong vi pham"]],
    body: tableData,
    theme: "striped",
    headStyles: { fillColor: [59, 130, 246] },
    columnStyles: {
      0: { cellWidth: 70 },
      1: { cellWidth: 60, halign: "center" },
    },
  });

  // Statistics
  const totalViolations = hourlyData.reduce((a, b) => a + b, 0);
  const peakHour = hourlyData.indexOf(Math.max(...hourlyData));

  doc.setFontSize(12);
  const finalY = doc.lastAutoTable.finalY + 15;
  doc.text("TONG KET:", 20, finalY);
  doc.setFontSize(10);
  doc.text(`- Tong so vi pham: ${totalViolations}`, 20, finalY + 7);
  doc.text(
    `- Gio cao diem: ${String(peakHour).padStart(2, "0")}:00 (${
      hourlyData[peakHour]
    } vi pham)`,
    20,
    finalY + 14
  );

  doc.save(`Analytics_${Date.now()}.pdf`);
}

// Export Analytics to CSV
async function exportAnalyticsToCSV() {
  const violations = await fetchRecentViolations();

  // Group by hour
  const hourlyData = new Array(24).fill(0);
  violations.forEach((v) => {
    const hour = new Date(v.date).getHours();
    hourlyData[hour]++;
  });

  let csv = `PHAN TICH VI PHAM TOC DO
Thoi gian xuat,${new Date().toLocaleString("vi-VN")}

Khung gio,So luong vi pham
`;

  hourlyData.forEach((count, hour) => {
    csv += `${String(hour).padStart(2, "0")}:00 - ${String(hour + 1).padStart(
      2,
      "0"
    )}:00,${count}\n`;
  });

  const totalViolations = hourlyData.reduce((a, b) => a + b, 0);
  const peakHour = hourlyData.indexOf(Math.max(...hourlyData));

  csv += `\nTONG KET
Tong so vi pham,${totalViolations}
Gio cao diem,${String(peakHour).padStart(2, "0")}:00 (${
    hourlyData[peakHour]
  } vi pham)
`;

  const blob = new Blob(["\uFEFF" + csv], { type: "text/csv;charset=utf-8;" });
  const link = document.createElement("a");
  link.href = URL.createObjectURL(blob);
  link.download = `Analytics_${Date.now()}.csv`;
  link.click();
}


