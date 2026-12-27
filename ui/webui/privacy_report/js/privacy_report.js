// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved
import {addWebUiListener, sendWithPromise} from 'chrome://resources/js/cr.js';
import {loadTimeData} from 'chrome://resources/js/load_time_data.js';

// Communication between JS and c++ layer
export function isAdBlockEnabled() {
  return sendWithPromise('isAdBlockEnabled');
}
export function isTrackerBlockEnabled() {
  return sendWithPromise('isTrackerBlockEnabled');
}
export function getBlockingData(interval) {
  return sendWithPromise('getBlockingData', interval);
}
export function openLinkInNewTab(link) {
     sendWithPromise('openLinkInNewTab', link);
}
export function closeActivityFromJS() {
     sendWithPromise('closeActivityFromJS');
}

window.closeActivityFromJS=closeActivityFromJS
window.openLinkInNewTab=openLinkInNewTab;
// End communication functions

// Generate the list of trackers/ads blocked per site into the HTML
export function createSiteDivs(websitesArray) {
  // Sort by total blocked (ads + trackers)
  const total = (row) => Number(row[1]) + Number(row[2]);
  websitesArray.sort((a, b) => total(b) - total(a));
  const tableWebsites = document.querySelector('.table.websites');
  const divs = tableWebsites.querySelectorAll('div');
  divs.forEach((div) => {
    if (!div.classList.contains('th')) {
      div.remove();
    }
  });
  for (let entry in websitesArray) {
    var sitenameDiv = document.createElement('div');
    var totalDiv = document.createElement('div');

    sitenameDiv.classList.add('sitename');
    sitenameDiv.innerHTML = `${websitesArray[entry][0]}`;

    totalDiv.classList.add('siteTotal');
    totalDiv.innerHTML = `${total(websitesArray[entry])}`;

    document.getElementsByClassName('table websites')[0].appendChild(
        sitenameDiv);
    document.getElementsByClassName('table websites')[0].appendChild(totalDiv);
  }
}

// Generate the list of trackers blocked into the HTML
export function createTrackerDivs(websitesArray) {
  // Sort by total blocked (ads + trackers)
  const total = (row) => Number(row[1]) + Number(row[2]);
  websitesArray.sort((a, b) => total(b) - total(a));
  const tableWebsites = document.querySelector('.table.trackers');
  const divs = tableWebsites.querySelectorAll('div');
  divs.forEach((div) => {
    if (!div.classList.contains('th')) {
      div.remove();
    }
  });
  for (let entry in websitesArray) {
    var sitenameDiv = document.createElement('div');
    var totalDiv = document.createElement('div');

    sitenameDiv.classList.add('sitename');
    sitenameDiv.innerHTML = `${websitesArray[entry][0]}`;

    totalDiv.classList.add('siteTotal');
    totalDiv.innerHTML = `${total(websitesArray[entry])}`;
    document.getElementsByClassName('table trackers')[0].appendChild(
        sitenameDiv);
    document.getElementsByClassName('table trackers')[0].appendChild(totalDiv);
  }
}

// Generate the list of Distributions blocked into the HTML
export function createDistributionDiv(distributionArray) {
  // Sort by count (index 1) in descending order
  distributionArray.sort((a, b) => b[1] - a[1]);

  const distributionContainer =
      document.querySelector('.distribution-container');
  const existingItems = distributionContainer.querySelectorAll(
      '.distribution-item');
  existingItems.forEach(item => item.remove());

  var totalBlocked = 0;
  for (let entry of distributionArray) {
    const purposeName = entry[0];
    const count = entry[1];
    const purposeID = entry[2];

    if (Number(count) == 0) {
        continue;
    }
    // Map purpose names to CSS class names and display labels
    let cssClass;
    switch (Number(purposeID)) {
      case 0:
        cssClass = 'dot-ads';
        break;
      case 1:
        cssClass = 'dot-privacy';
        break;
      case 2:
        cssClass = 'dot-partners';
        break;
      case 3:
        cssClass = 'dot-security';
        break;
      case 4:
        cssClass = 'dot-annoyances';
        break;
      case 5:
        cssClass = 'dot-cookie-warnings';
        break;
      case 6:
        cssClass = 'dot-mobile-app-ads';
        break;
      case 7:
        cssClass = 'dot-social-widgets';
        break;
      case 8:
        cssClass = 'dot-other';
        break;
      default:
        continue;
    }
    const distItem = document.createElement('div');
    distItem.classList.add('distribution-item');

    const dotSpan = document.createElement('span');
    dotSpan.classList.add('distribution-dot', cssClass);
    dotSpan.setAttribute('title', purposeName);

    const countSpan = document.createElement('span');
    countSpan.classList.add('distribution-count');
    countSpan.textContent = count.toLocaleString();

    const labelSpan = document.createElement('span');
    labelSpan.classList.add('distribution-label');
    labelSpan.textContent = purposeName;

    distItem.appendChild(dotSpan);
    distItem.appendChild(labelSpan);
    distItem.appendChild(countSpan);

    distributionContainer.appendChild(distItem);
    totalBlocked += Number(count);
  }
  document.getElementById('totalBlocked').textContent = `${totalBlocked}`;
}
export function formatTime(seconds) {
  if (seconds <= 60) {
    return seconds.toFixed(2) + ' s';
  }
  const hours = Math.floor(seconds / 3600);
  const minutes = Math.floor((seconds % 3600) / 60);

  // Pad with leading zeros if necessary
  const paddedHours = String(hours).padStart(2, '0');
  const paddedMinutes = String(minutes).padStart(2, '0');
  return `${paddedHours} h ${paddedMinutes} m`;
}

export function formatData(megabytes) {
  if (megabytes <= 1000) {
    return `${megabytes.toFixed(2)} MB`;
  }
  // Convert megabytes to gigabytes
  const gigabytes = megabytes / 1024;

  const formattedGigabytes =
      gigabytes.toFixed(2);  // Format to 2 decimal places

  return `${formattedGigabytes} GB`;
}

// The main function for updating the site data
export async function updateState() {
 try {
    var interval = document.getElementById('timeperiod').value;
    var adBlockEnabled = await isAdBlockEnabled();
    var trackerBlockEnabled = await isTrackerBlockEnabled();
    var blockingData = await getBlockingData(interval);
    var totalBlocked = parseInt(blockingData[1]);
    var timeSaved = Math.round((totalBlocked * 0.02)* 100) / 100;
    var bandwidthSaved = Math.round((totalBlocked * 15) *100) / 100000.0;

    // Create the list for the ads blocked / tracker sites blocked / distributions blocked
    createTrackerDivs(blockingData[2]);
    createSiteDivs(blockingData[3]);
    createDistributionDiv(blockingData[4]);

    document.getElementById('timeSavedNumber').innerHTML = formatTime(timeSaved);
    document.getElementById('bandwidthNumber').innerHTML = formatData(bandwidthSaved);
    updateReport(
        adBlockEnabled, trackerBlockEnabled)
  } catch (error) {
    updateReport(false, false)
    document.getElementById('errorMessage').innerHTML = "Error: Something went wrong";
  } finally {
    document.body.style.visibility = 'visible';
  }
}

// Update all visual elements based on the enabled Adblocking level
export function updateReport(adBlockEnabled, trackerBlockEnabled) {
  const mainShield = document.getElementById('mainShield');
  const notification = document.getElementById('notification');
  const pageHeader = document.getElementById('pageHeader');
  const bandwidthBox = document.getElementById('bandwidthBox');
  const timeBox = document.getElementById('timeBox');

  // Update common elements
  notification.className = 'hidden notification';
  pageHeader.className = '';

  // Update shield icon based on enabled state
  if (adBlockEnabled && trackerBlockEnabled) {
    mainShield.src = 'img/report_icon_full.svg';
  } else if (adBlockEnabled || trackerBlockEnabled) {
    mainShield.src = 'img/report_icon_half.svg';
  } else {
    mainShield.src = 'img/report_icon_disabled.svg';
    notification.className = 'notification';
    pageHeader.className = 'disabled';
  }

  // Update box designs
  const bandwidthBoxClass = (adBlockEnabled || trackerBlockEnabled) ?
      'box green' :
      'box green disabled';
  const timeBoxClass = (adBlockEnabled || trackerBlockEnabled) ?
      'box green' :
      'box green disabled';

  bandwidthBox.className = bandwidthBoxClass;
  timeBox.className = timeBoxClass;
}

document.getElementById('timeperiod').addEventListener('change', updateState);
window.addEventListener('load', updateState);
document.body.style.display = 'block';
document.body.style.visibility = 'visible';
