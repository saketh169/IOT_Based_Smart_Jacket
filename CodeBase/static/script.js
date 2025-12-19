// Update data every 500ms for real-time feel
let updateInterval = setInterval(updateDashboard, 500);

function updateDashboard() {
    fetch('/api/data')
        .then(response => response.json())
        .then(data => {
            updateSensorValues(data);
            updatePredictionValues(data);
            updateTimestamp(data);
        })
        .catch(error => {
            console.error('Error fetching data:', error);
            // Retry on error
            clearInterval(updateInterval);
            updateInterval = setInterval(updateDashboard, 500);
        });
}

function updateSensorValues(data) {
    // Blynk Sensors (5 values - as fetched, no conversion)
    const bodyTemp = data.blynk.body_temp;
    const bodyTempElement = document.getElementById('body-temp');
    if (bodyTemp !== null && bodyTemp !== undefined) {
        bodyTempElement.textContent = bodyTemp;
    } else {
        bodyTempElement.textContent = '--';
    }
    
    const hr = data.blynk.hr;
    const hrElement = document.getElementById('hr');
    if (hr !== null && hr !== undefined) {
        hrElement.textContent = hr;
    } else {
        hrElement.textContent = '--';
    }
    
    const spo2 = data.blynk.spo2;
    const spo2Element = document.getElementById('spo2');
    if (spo2 !== null && spo2 !== undefined) {
        spo2Element.textContent = spo2;
    } else {
        spo2Element.textContent = '--';
    }
    
    const fever = data.blynk.fever;
    document.getElementById('fever').textContent = 
        fever !== null && fever !== undefined ? fever : '--';
    
    const position = data.blynk.position;
    document.getElementById('position').textContent = 
        position !== null && position !== undefined ? position : '--';
    
    // Arduino Sensors (3 values - as fetched, no conversion)
    const envTemp = data.arduino.env_temp;
    const envTempElement = document.getElementById('env-temp');
    if (envTemp !== null && envTemp !== undefined) {
        envTempElement.textContent = envTemp;
    } else {
        envTempElement.textContent = '--';
    }
    
    const humidity = data.arduino.humidity;
    const humidityElement = document.getElementById('humidity');
    if (humidity !== null && humidity !== undefined) {
        humidityElement.textContent = humidity;
    } else {
        humidityElement.textContent = '--';
    }
    
    const aqi = data.arduino.aqi;
    const aqiElement = document.getElementById('aqi');
    if (aqi !== null && aqi !== undefined && aqi !== '') {
        // AQI as fetched - display as-is
        aqiElement.textContent = aqi;
    } else {
        aqiElement.textContent = '--';
    }
    
    // Data source indicator
    const dataSource = document.getElementById('data-source');
    if (dataSource) {
        dataSource.textContent = data.data_source || 'Fetching...';
    }
}

function updatePredictionValues(data) {
    const prediction = data.prediction;
    
    // Status
    const statusBox = document.getElementById('status-box');
    const statusValue = document.getElementById('status');
    
    statusBox.classList.remove('status-healthy', 'status-unhealthy');
    
    if (prediction.status === 'Healthy') {
        statusBox.classList.add('status-healthy');
        statusValue.textContent = 'HEALTHY';
    } else if (prediction.status === 'Unhealthy') {
        statusBox.classList.add('status-unhealthy');
        statusValue.textContent = 'UNHEALTHY';
    } else {
        statusValue.textContent = prediction.status;
    }
    
    // Confidence
    let confidence = prediction.confidence;
    // Handle both decimal (0-1) and percentage (0-100) formats
    if (confidence > 1) {
        confidence = Math.round(confidence);
    } else {
        confidence = Math.round(confidence * 100);
    }
    document.getElementById('confidence-fill').style.width = confidence + '%';
    document.getElementById('confidence').textContent = confidence + '%';
    
    // Risk Level
    const riskBox = document.getElementById('risk-level');
    riskBox.textContent = prediction.risk_level;
    riskBox.parentElement.classList.remove('risk-low', 'risk-medium', 'risk-high', 'risk-critical');
    
    const riskClass = 'risk-' + prediction.risk_level.toLowerCase();
    riskBox.parentElement.classList.add(riskClass);
    
    // Issues
    const internalIssuesList = document.getElementById('internal-issues');
    internalIssuesList.innerHTML = '';
    
    if (prediction.internal_issues && prediction.internal_issues.length > 0) {
        prediction.internal_issues.forEach(issue => {
            const li = document.createElement('li');
            li.textContent = issue;
            internalIssuesList.appendChild(li);
        });
    } else {
        const li = document.createElement('li');
        li.textContent = 'No health issues detected';
        li.style.opacity = '0.6';
        internalIssuesList.appendChild(li);
    }
    
    const externalIssuesList = document.getElementById('external-issues');
    externalIssuesList.innerHTML = '';
    
    if (prediction.external_issues && prediction.external_issues.length > 0) {
        prediction.external_issues.forEach(issue => {
            const li = document.createElement('li');
            li.textContent = issue;
            externalIssuesList.appendChild(li);
        });
    } else {
        const li = document.createElement('li');
        li.textContent = 'Environment conditions normal';
        li.style.opacity = '0.6';
        externalIssuesList.appendChild(li);
    }
}

function updateTimestamp(data) {
    const timestamp = document.getElementById('timestamp');
    timestamp.textContent = data.timestamp;
    timestamp.style.animation = 'none';
    setTimeout(() => {
        timestamp.style.animation = 'pulse 0.5s ease';
    }, 10);
}

function animateValue(element, newValue) {
    const currentValue = parseFloat(element.textContent);
    
    if (isNaN(currentValue)) {
        element.textContent = newValue;
        element.style.animation = 'none';
        setTimeout(() => {
            element.style.animation = 'numberChange 0.4s ease';
        }, 10);
        return;
    }
    
    const difference = newValue - currentValue;
    if (Math.abs(difference) < 0.01) return;
    
    element.textContent = newValue;
    element.style.animation = 'none';
    setTimeout(() => {
        element.style.animation = 'numberChange 0.4s ease';
    }, 10);
}

// Initial update
updateDashboard();
