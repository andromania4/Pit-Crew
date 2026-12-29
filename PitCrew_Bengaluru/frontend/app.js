const places = [
    { name: 'MG Road', lat: 12.9756, lon: 77.6068 },
    { name: 'Indiranagar', lat: 12.9784, lon: 77.6408 },
    { name: 'Koramangala', lat: 12.9352, lon: 77.6245 },
    { name: 'Jayanagar', lat: 12.9250, lon: 77.5938 },
    { name: 'Majestic', lat: 12.9767, lon: 77.5713 },
    { name: 'Hebbal', lat: 13.0358, lon: 77.5970 },
    { name: 'Whitefield', lat: 12.9698, lon: 77.7500 },
    { name: 'Electronic City', lat: 12.8399, lon: 77.6770 },
    { name: 'Yelahanka', lat: 13.1007, lon: 77.5963 },
    { name: 'HSR Layout', lat: 12.9116, lon: 77.6389 },
    { name: 'Marathahalli', lat: 12.9591, lon: 77.6974 },
    { name: 'Rajajinagar', lat: 12.9982, lon: 77.5530 },
    { name: 'Banashankari', lat: 12.9255, lon: 77.5468 },
    { name: 'Malleshwaram', lat: 13.0031, lon: 77.5643 },
    { name: 'JP Nagar', lat: 12.9063, lon: 77.5857 },
    { name: 'Bellandur', lat: 12.9259, lon: 77.6762 }
];

let latestState = null;
let tickTimer = null;
let map;
let driverMarkers = [];
let requestMarkers = [];
const routeLayerByRide = new Map();
const routeQueue = [];
let routeWorkerRunning = false;
let manualPickupMarker = null;
let manualDropMarker = null;
let manualPickupCoords = null;
let manualDropCoords = null;
let manualPickStep = 'pickup';
let lastManualTrailLayer = null;
let lastManualTrailRideId = null;
let pendingManualCoords = null;
const exactCoordsByRideId = new Map();

const $ = id => document.getElementById(id);

function downloadFile(filename, content, mimeType) {
    const blob = new Blob([content], { type: mimeType });
    const url = URL.createObjectURL(blob);
    const link = document.createElement('a');
    link.href = url;
    link.download = filename;
    document.body.appendChild(link);
    link.click();
    link.remove();
    URL.revokeObjectURL(url);
}

function formatTimestamp(epochSeconds) {
    if (!epochSeconds) return '';
    return new Date(epochSeconds * 1000).toLocaleTimeString('en-IN', {
        hour: '2-digit',
        minute: '2-digit',
        second: '2-digit',
        hour12: false
    });
}

function downloadLogsCsv() {
    if (!latestState || !latestState.logs) return;
    const header = 'id,tick,time,category,message';
    const rows = latestState.logs.map(l =>
        `${l.id},${l.tick},"${formatTimestamp(l.timestamp)}","${l.category}","${String(l.message).replace(/"/g, '""')}"`
    );
    downloadFile('pitcrew_activity_logs.csv', [header, ...rows].join('\n'), 'text/csv;charset=utf-8');
}

function downloadLogsJson() {
    if (!latestState || !latestState.logs) return;
    downloadFile('pitcrew_activity_logs.json', JSON.stringify(latestState.logs, null, 2), 'application/json');
}

function downloadAllDriversCsv() {
    if (!latestState || !latestState.drivers) return;
    const header = 'driver_id,current_zone,busy,trips_completed,last_from,last_to';
    const rows = latestState.drivers.map(d => {
        const fromName = places[d.lastFrom] ? places[d.lastFrom].name : d.lastFrom;
        const toName = places[d.lastTo] ? places[d.lastTo].name : d.lastTo;
        return `${d.id},"${d.place}",${d.busy ? 'YES' : 'NO'},${d.trips || 0},"${fromName}","${toName}"`;
    });
    downloadFile('pitcrew_drivers.csv', [header, ...rows].join('\n'), 'text/csv;charset=utf-8');
}

window.downloadDriverData = function(driverId) {
    if (!latestState) return;
    const driver = latestState.drivers.find(d => d.id === driverId);
    if (!driver) return;
    const driverHistory = latestState.history.filter(h => h.driver === driverId);
    const payload = {
        driver: {
            id: driver.id,
            currentZone: driver.place,
            busy: driver.busy,
            tripsCompleted: driver.trips || 0,
            lastFrom: places[driver.lastFrom] ? places[driver.lastFrom].name : driver.lastFrom,
            lastTo: places[driver.lastTo] ? places[driver.lastTo].name : driver.lastTo
        },
        recentRides: driverHistory.map(h => ({
            rideId: h.id,
            from: places[h.from] ? places[h.from].name : h.from,
            to: places[h.to] ? places[h.to].name : h.to,
            type: h.manual ? 'MANUAL' : 'AUTO'
        }))
    };
    downloadFile(`pitcrew_driver_${driverId}.json`, JSON.stringify(payload, null, 2), 'application/json');
};

function findNearestPlaceIndex(lat, lng) {
    const toRad = deg => (deg * Math.PI) / 180;
    const lat1 = toRad(lat);
    let bestIndex = 0;
    let bestDist = Infinity;

    places.forEach((place, index) => {
        const dLat = toRad(place.lat - lat);
        const dLng = toRad(place.lon - lng);
        const a = Math.sin(dLat / 2) * Math.sin(dLat / 2) +
                  Math.cos(lat1) * Math.cos(toRad(place.lat)) *
                  Math.sin(dLng / 2) * Math.sin(dLng / 2);
        const dist = 2 * Math.atan2(Math.sqrt(a), Math.sqrt(1 - a));
        if (dist < bestDist) {
            bestDist = dist;
            bestIndex = index;
        }
    });

    return bestIndex;
}

function setManualPoint(role, lat, lng, snappedIndex = null) {
    const index = snappedIndex !== null ? snappedIndex : findNearestPlaceIndex(lat, lng);
    const place = places[index];

    if (role === 'pickup') {
        $('pickup').value = String(index);
        manualPickupCoords = { lat, lon: lng, index };
        if (manualPickupMarker) map.removeLayer(manualPickupMarker);
        manualPickupMarker = L.circleMarker([lat, lng], {
            radius: 8, color: '#ffffff', fillColor: '#38bdf8', fillOpacity: 1, weight: 2
        }).addTo(map).bindTooltip(`Manual pickup → ${place.name}`);
        manualPickStep = 'drop';
        $('bookingMessage').textContent = `Pickup pinned near ${place.name}. Click map for destination.`;
        $('bookingMessage').className = 'message';
    } else {
        $('drop').value = String(index);
        manualDropCoords = { lat, lon: lng, index };
        if (manualDropMarker) map.removeLayer(manualDropMarker);
        manualDropMarker = L.circleMarker([lat, lng], {
            radius: 8, color: '#ffffff', fillColor: '#fb7185', fillOpacity: 1, weight: 2
        }).addTo(map).bindTooltip(`Manual drop-off → ${place.name}`);
        manualPickStep = 'pickup';
        $('bookingMessage').textContent = `Destination pinned near ${place.name}. Ready to request.`;
        $('bookingMessage').className = 'message';
    }
}

function clearManualPins() {
    if (manualPickupMarker) {
        map.removeLayer(manualPickupMarker);
        manualPickupMarker = null;
    }
    if (manualDropMarker) {
        map.removeLayer(manualDropMarker);
        manualDropMarker = null;
    }
    manualPickupCoords = null;
    manualDropCoords = null;
    manualPickStep = 'pickup';
    $('bookingMessage').textContent = 'Map pins cleared. Click map to pin pickup, then destination.';
    $('bookingMessage').className = 'message';
}

function initializeMap() {
    map = L.map('cityMap', { zoomControl: true }).setView([12.9716, 77.5946], 11);
    L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png', {
        maxZoom: 19,
        attribution: '&copy; <a href="https://www.openstreetmap.org/copyright">OpenStreetMap contributors</a>',
        crossOrigin: true
    }).addTo(map);

    places.forEach((place, index) => {
        L.circleMarker([place.lat, place.lon], {
            radius: 6, color: '#9aa9bd', fillColor: '#1b2a40', fillOpacity: 1, weight: 2
        }).addTo(map).bindTooltip(`${index + 1}. ${place.name} · click to set point`)
          .on('click', (event) => {
              L.DomEvent.stopPropagation(event);
              setManualPoint(manualPickStep, place.lat, place.lon, index);
          });
    });

    map.on('click', (event) => {
        setManualPoint(manualPickStep, event.latlng.lat, event.latlng.lng);
    });
}

function populateLocations() {
    places.forEach((place, index) => {
        $('pickup').add(new Option(place.name, index));
        $('drop').add(new Option(place.name, index));
    });
    $('pickup').value = '0';
    $('drop').value = '2';
}

function driverIcon(busy, id) {
    const colour = busy ? '#f59e0b' : '#22c55e';
    return L.divIcon({
        className: '',
        html: `<div class="driver-pin" style="--pin:${colour}"><span>${id}</span></div>`,
        iconSize: [30, 30],
        iconAnchor: [15, 15]
    });
}

async function drawRideRoute(ride) {
    if (routeLayerByRide.has(ride.id) || routeQueue.some(item => item.id === ride.id)) return;
    routeQueue.push(ride);
    processRouteQueue();
}

async function processRouteQueue() {
    if (routeWorkerRunning) return;
    routeWorkerRunning = true;
    while (routeQueue.length) {
        const ride = routeQueue.shift();
        await fetchAndDrawRoute(ride);
        if (routeQueue.length) await new Promise(resolve => setTimeout(resolve, 1100));
    }
    routeWorkerRunning = false;
}

async function fetchAndDrawRoute(ride) {
    const from = places[ride.from];
    const to = places[ride.to];
    if (!from || !to) return;

    const url = `https://router.project-osrm.org/route/v1/driving/${from.lon},${from.lat};${to.lon},${to.lat}?overview=full&geometries=geojson`;
    try {
        const response = await fetch(url);
        if (!response.ok) throw new Error('Route service unavailable');
        const data = await response.json();
        if (!data.routes || !data.routes.length) throw new Error('No route returned');
        const layer = L.geoJSON(data.routes[0].geometry, {
            style: { color: '#38bdf8', weight: 5, opacity: 0.85 }
        }).addTo(map);
        routeLayerByRide.set(ride.id, layer);
    } catch (_error) {
        const fallback = L.polyline([[from.lat, from.lon], [to.lat, to.lon]], {
            color: '#f59e0b', weight: 3, dashArray: '7 8'
        }).addTo(map);
        routeLayerByRide.set(ride.id, fallback);
    }
}

function clearLastManualTrail() {
    if (lastManualTrailLayer) {
        map.removeLayer(lastManualTrailLayer);
        lastManualTrailLayer = null;
    }
    lastManualTrailRideId = null;
}

async function drawLastManualTrail(ride) {
    const fromPlace = places[ride.from];
    const toPlace = places[ride.to];
    if (!fromPlace || !toPlace) return;

    const exact = exactCoordsByRideId.get(ride.id);
    const from = exact ? exact.from : { lat: fromPlace.lat, lon: fromPlace.lon };
    const to = exact ? exact.to : { lat: toPlace.lat, lon: toPlace.lon };

    clearLastManualTrail();
    lastManualTrailRideId = ride.id;
    const label = `Last manual ride #${ride.id} · D${ride.driver}: ${fromPlace.name} → ${toPlace.name}`;
    const style = { color: '#22c55e', weight: 4, opacity: 0.9, dashArray: '8 6' };
    const url = `https://router.project-osrm.org/route/v1/driving/${from.lon},${from.lat};${to.lon},${to.lat}?overview=full&geometries=geojson`;

    try {
        const response = await fetch(url);
        if (!response.ok) throw new Error('Route service unavailable');
        const data = await response.json();
        if (!data.routes || !data.routes.length) throw new Error('No route returned');
        if (lastManualTrailRideId !== ride.id) return;

        // Anchor the start and end of the rendered trail directly onto the exact clicked pins.
        const geometry = data.routes[0].geometry;
        if (geometry && geometry.type === 'LineString' && Array.isArray(geometry.coordinates)) {
            const coords = [[from.lon, from.lat], ...geometry.coordinates, [to.lon, to.lat]];
            lastManualTrailLayer = L.geoJSON({ type: 'LineString', coordinates: coords }, { style })
                .addTo(map)
                .bindTooltip(label, { sticky: true });
        } else {
            lastManualTrailLayer = L.geoJSON(geometry, { style })
                .addTo(map)
                .bindTooltip(label, { sticky: true });
        }
    } catch (_error) {
        if (lastManualTrailRideId !== ride.id) return;
        lastManualTrailLayer = L.polyline([[from.lat, from.lon], [to.lat, to.lon]], style)
            .addTo(map)
            .bindTooltip(label, { sticky: true });
    }
}

function renderMap(state) {
    driverMarkers.forEach(marker => map.removeLayer(marker));
    requestMarkers.forEach(marker => map.removeLayer(marker));
    driverMarkers = [];
    requestMarkers = [];
    const activeIds = new Set(state.activeRides.map(ride => ride.id));
    for (const [rideId, layer] of routeLayerByRide.entries()) {
        if (!activeIds.has(rideId)) {
            map.removeLayer(layer);
            routeLayerByRide.delete(rideId);
        }
    }
    for (let i = routeQueue.length - 1; i >= 0; i--) {
        if (!activeIds.has(routeQueue[i].id)) routeQueue.splice(i, 1);
    }

    state.drivers.forEach(driver => {
        const place = places[driver.node];
        const marker = L.marker([place.lat, place.lon], { icon: driverIcon(driver.busy, driver.id) })
            .addTo(map)
            .bindPopup(`<b>Driver ${driver.id}</b><br>${place.name}<br>${driver.busy ? 'On ride' : 'Available'} · ${driver.trips || 0} trips`);
        driverMarkers.push(marker);
    });

    state.activeRides.forEach(ride => {
        const from = places[ride.from];
        const to = places[ride.to];
        requestMarkers.push(L.marker([from.lat, from.lon]).addTo(map).bindPopup(`Ride ${ride.id}: pickup · ${from.name}`));
        requestMarkers.push(L.marker([to.lat, to.lon]).addTo(map).bindPopup(`Ride ${ride.id}: drop-off · ${to.name}`));
        drawRideRoute(ride);
    });

    const lastManual = (state.history || []).find(ride => ride.manual);
    if (!lastManual) {
        exactCoordsByRideId.clear();
        clearLastManualTrail();
    } else {
        if (pendingManualCoords &&
            pendingManualCoords.pickup === lastManual.from &&
            pendingManualCoords.drop === lastManual.to &&
            lastManual.id !== lastManualTrailRideId) {
            exactCoordsByRideId.set(lastManual.id, {
                from: pendingManualCoords.from,
                to: pendingManualCoords.to
            });
            pendingManualCoords = null;
        }
        if (lastManual.id !== lastManualTrailRideId) {
            drawLastManualTrail(lastManual);
        }
    }
}

function renderTree(state) {
    const xPositions = [0.295, 0.463, 0.382, 0.231, 0.121, 0.247, 1.000, 0.641, 0.244, 0.453, 0.741, 0.031, 0.000, 0.086, 0.191, 0.637];
    const yPositions = [0.520, 0.531, 0.365, 0.326, 0.525, 0.751, 0.498, 0.000, 1.000, 0.275, 0.457, 0.607, 0.328, 0.626, 0.255, 0.330];

    function buildNode(drivers, bounds, depth) {
        if (drivers.length <= 4 || depth >= 6) {
            return { leaf: true, drivers, depth };
        }

        const middleX = (bounds.minX + bounds.maxX) / 2;
        const middleY = (bounds.minY + bounds.maxY) / 2;
        const quadrants = [[], [], [], []];

        drivers.forEach(driver => {
            const x = xPositions[driver.node];
            const y = yPositions[driver.node];
            const east = x >= middleX;
            const north = y >= middleY;
            const quadrant = (north ? 0 : 2) + (east ? 1 : 0);
            quadrants[quadrant].push(driver);
        });

        const childBounds = [
            { minX: bounds.minX, maxX: middleX, minY: middleY, maxY: bounds.maxY },
            { minX: middleX, maxX: bounds.maxX, minY: middleY, maxY: bounds.maxY },
            { minX: bounds.minX, maxX: middleX, minY: bounds.minY, maxY: middleY },
            { minX: middleX, maxX: bounds.maxX, minY: bounds.minY, maxY: middleY }
        ];

        return {
            leaf: false,
            drivers: [],
            depth,
            children: quadrants.map((group, index) => buildNode(group, childBounds[index], depth + 1))
        };
    }

    function renderNode(node, label) {
        const records = node.drivers.map(driver => `D${driver.id} · ${places[driver.node].name}`).join('<br>');
        const children = node.children ? `<div class="quad-children">${node.children.map((child, index) => renderNode(child, ['NW', 'NE', 'SW', 'SE'][index])).join('')}</div>` : '';
        return `<div class="quad-node ${node.leaf ? 'leaf' : 'branch'}"><b>${label}</b><small>Depth ${node.depth} · ${node.leaf ? node.drivers.length + ' driver(s)' : 'subdivided'}</small>${records ? `<span>${records}</span>` : ''}${children}</div>`;
    }

    const root = buildNode(state.drivers, { minX: 0, maxX: 1, minY: 0, maxY: 1 }, 0);
    $('treeView').innerHTML = `<div class="tree-root"><b>Bengaluru service area</b><small>${state.drivers.length} driver points · bucket capacity 4</small></div>${renderNode(root, 'ROOT')}`;
}

function render(state) {
    latestState = state;
    const stats = state.stats;
    $('requests').textContent = stats.arrivals;
    $('assigned').textContent = stats.assigned;
    $('completed').textContent = stats.completed;
    $('queued').textContent = stats.queued;
    $('surge').textContent = `${(stats.surgePercent / 100).toFixed(2)}×`;
    $('surgeHint').textContent = stats.surgePercent >= 175 ? 'Very high demand' : stats.surgePercent >= 125 ? 'Demand elevated' : 'Normal demand';
    const serverClock = formatTimestamp(stats.serverTime);
    $('tickText').textContent = serverClock ? `TICK ${stats.tick} · ${serverClock}` : `TICK ${stats.tick}`;
    $('statusText').textContent = stats.running ? 'RUNNING' : 'PAUSED';
    $('statusLamp').classList.toggle('running', stats.running);
    $('driverCount').textContent = `${state.drivers.length} TOTAL`;
    $('activeCount').textContent = state.activeRides.length;
    $('logCount').textContent = (state.logs || []).length;

    $('driverList').innerHTML = state.drivers.map(driver =>
        `<div class="driver-row">
            <span class="driver-status ${driver.busy ? 'busy' : ''}"></span>
            <b>D${driver.id}</b>
            <span>${places[driver.node].name} (${driver.trips || 0})</span>
            <em>${driver.busy ? 'BUSY' : 'FREE'}</em>
            <button class="mini-btn" onclick="downloadDriverData(${driver.id})" title="Download Driver ${driver.id} JSON">↓</button>
        </div>`
    ).join('');

    $('activeRides').classList.toggle('empty', !state.activeRides.length);
    $('activeRides').innerHTML = state.activeRides.length ? state.activeRides.map(ride =>
        `<div class="ride-row"><b>#${ride.id}</b><span>D${ride.driver}</span><span>${places[ride.from].name} → ${places[ride.to].name}</span><em>${ride.remaining}t</em></div>`
    ).join('') : 'No active rides.';

    $('history').classList.toggle('empty', !state.history.length);
    $('history').innerHTML = state.history.length ? state.history.map(ride =>
        `<div class="ride-row"><b>#${ride.id}</b><span>D${ride.driver}</span><span>${places[ride.from].name} → ${places[ride.to].name}</span><em>${ride.manual ? 'MANUAL' : 'DONE'}</em></div>`
    ).join('') : 'No completed rides.';

    const logs = state.logs || [];
    $('activityLog').classList.toggle('empty', !logs.length);
    $('activityLog').innerHTML = logs.length ? logs.map(log => {
        const ts = formatTimestamp(log.timestamp);
        const timeSub = ts ? `<div style="font-size:9px;opacity:.72;line-height:1.15">${ts}</div>` : '';
        return `<div class="log-row"><small>T${log.tick}${timeSub}</small><span class="log-tag ${log.category}">${log.category}</span><span>${log.message}</span></div>`;
    }).join('') : 'No activity yet.';

    renderMap(state);
    renderTree(state);
}

async function command(action, extra = {}) {
    try {
        const response = action === 'state'
            ? await fetch('/api/state')
            : await fetch('/api/command', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ action, ...extra })
            });
        if (!response.ok) {
            throw new Error(`C engine returned HTTP ${response.status}`);
        }
        const state = await response.json();
        render(state);
        return state;
    } catch (error) {
        alert(error.message);
        return null;
    }
}

function startTicks() {
    if (tickTimer) clearInterval(tickTimer);
    tickTimer = setInterval(() => {
        if (latestState && latestState.stats.running) command('tick');
    }, 1000);
}

async function makeBooking() {
    const pickup = Number($('pickup').value);
    const drop = Number($('drop').value);
    if (pickup === drop) {
        $('bookingMessage').textContent = 'Pickup and destination must be different.';
        $('bookingMessage').className = 'message error';
        return;
    }
    pendingManualCoords = {
        pickup,
        drop,
        from: (manualPickupCoords && manualPickupCoords.index === pickup)
            ? { lat: manualPickupCoords.lat, lon: manualPickupCoords.lon }
            : { lat: places[pickup].lat, lon: places[pickup].lon },
        to: (manualDropCoords && manualDropCoords.index === drop)
            ? { lat: manualDropCoords.lat, lon: manualDropCoords.lon }
            : { lat: places[drop].lat, lon: places[drop].lon }
    };
    const state = await command('request', { pickup, drop, source: 'manual' });
    pendingManualCoords = null;
    if (state) {
        const latestLog = (state.logs && state.logs[0]) ? state.logs[0] : null;
        const wasQueued = Boolean(latestLog && latestLog.category === 'MANUAL' && latestLog.message.includes('queued'));
        if (wasQueued) {
            $('bookingMessage').textContent =
                `Manual ride queued (all drivers busy): ${places[pickup].name} → ${places[drop].name}. Check Activity Log.`;
        } else {
            const lastManual = (state.history || []).find(ride => ride.manual && ride.from === pickup && ride.to === drop)
                || (state.history || []).find(ride => ride.manual);
            const driverLabel = lastManual ? `Driver D${lastManual.driver}` : 'Driver assigned';
            const distMatch = latestLog && latestLog.message ? latestLog.message.match(/\(([^)]+)\)/) : null;
            const distNote = distMatch ? ` (${distMatch[1]})` : '';
            $('bookingMessage').textContent =
                `Assigned ${driverLabel} · ${places[pickup].name} → ${places[drop].name}${distNote}.`;
        }
        $('bookingMessage').className = 'message success';
    }
}

document.querySelectorAll('[data-action]').forEach(button => {
    button.addEventListener('click', async () => {
        const action = button.dataset.action;
        if (action === 'start') {
            await command('start');
            startTicks();
        } else if (action === 'pause') {
            await command('pause');
        } else {
            await command(action);
        }
    });
});

$('pickup').addEventListener('change', () => {
    manualPickupCoords = null;
    if (manualPickupMarker) {
        map.removeLayer(manualPickupMarker);
        manualPickupMarker = null;
    }
});
$('drop').addEventListener('change', () => {
    manualDropCoords = null;
    if (manualDropMarker) {
        map.removeLayer(manualDropMarker);
        manualDropMarker = null;
    }
});
$('requestButton').addEventListener('click', makeBooking);
$('clearPinsButton').addEventListener('click', clearManualPins);
$('downloadLogsCsvBtn').addEventListener('click', downloadLogsCsv);
$('downloadLogsJsonBtn').addEventListener('click', downloadLogsJson);
$('downloadDriversCsvBtn').addEventListener('click', downloadAllDriversCsv);
$('mapButton').addEventListener('click', () => {
    $('cityMap').scrollIntoView({ behavior: 'smooth', block: 'center' });
    setTimeout(() => map.invalidateSize(), 250);
});
$('treeButton').addEventListener('click', () => $('treeModal').classList.remove('hidden'));
$('closeTree').addEventListener('click', () => $('treeModal').classList.add('hidden'));
initializeMap();
populateLocations();

(async function initializeDashboard() {
    const state = await command('state');
    if (state) {
        render(state);
        startTicks();
    }
})();
