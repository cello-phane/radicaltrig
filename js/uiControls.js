/**
 * UI Controls and Results Display
 * Manages slider synchronization, panel behavior, and results formatting
 */

// ============================================================================
// CONTROL ELEMENT REFERENCES
// ============================================================================

const Controls = {
  // Vector controls
  uLength: document.getElementById("uLength"),
  uAngle: document.getElementById("uAngle"),
  vLength: document.getElementById("vLength"),
  vAngle: document.getElementById("vAngle"),

  // Angle mode selector
  angleMode: document.getElementById("angleMode"),

  // Simple RAU controls
  simpleSliderParam: document.getElementById("paramSlider"),
  introPhaseTextBox: document.getElementById("paramValue"),
};

// ============================================================================
// SLIDER-TEXTBOX SYNCHRONIZATION
// ============================================================================

/**
 * Create bidirectional sync between slider and textbox
 * @param {HTMLElement} slider - Range input element
 * @param {HTMLElement} textbox - Text input element
 * @param {Function} [callback] - Called on value change
 */
function syncSliderTextbox(slider, textbox, callback) {
  if (!slider || !textbox) return;

  // Slider -> Textbox
  slider.addEventListener("input", () => {
    textbox.value = slider.value;
    if (callback) callback(parseFloat(slider.value));
  });

  // Textbox -> Slider with validation
  textbox.addEventListener("change", () => {
    const min = parseFloat(slider.min);
    const max = parseFloat(slider.max);
    let value = parseFloat(textbox.value);

    // Validate and clamp
    if (isNaN(value)) {
      value = parseFloat(slider.value);
    } else {
      value = Math.max(min, Math.min(max, value));
    }

    slider.value = value;
    textbox.value = value;

    if (callback) callback(value);
  });
}

/**
 * Initialize all slider-textbox pairs
 */
function initializeSliderSync() {
  // Setup bidirectional sync for intro phase
  syncSliderTextbox(
    Controls.simpleSliderParam,
    Controls.introPhaseTextBox,
    (value) => {
      setSection1Phase(value);
      updateResultsDisplay();
    },
  );
}

// Initialize on load
document.addEventListener("DOMContentLoaded", initializeSliderSync);

// ============================================================================
// PANEL UI
// ============================================================================

/**
 * Initialize draggable panel functionality
 */
function initUI() {
  const panel = document.getElementById("formulaPanel");
  const header = document.getElementById("formulaHeader");
  const chevron = document.getElementById("formulaChevron");
  const headerControls = document.getElementById("toggleHeaderControls");
  const angleModeSidebar = document.getElementById("angleModeSidebar");
  const precisionControl = document.getElementById("precisionControl");

  if (!panel || !header || !chevron) return;

  let isSlim = false;
  let areHeaderControlsVisible = true;

  // Toggle panel collapse
  chevron.addEventListener("click", () => {
    isSlim = !isSlim;
    panel.classList.toggle("slim", isSlim);
    chevron.textContent = isSlim ? "▶" : "◀";

    // Re-render MathJax when expanding
    if (!isSlim && window.MathJax) {
      MathJax.typesetPromise().catch((err) =>
        console.error("MathJax error:", err),
      );
    }
  });

  // Toggle header controls visibility
  if (headerControls) {
    headerControls.addEventListener("click", () => {
      areHeaderControlsVisible = !areHeaderControlsVisible;

      // Toggle precision control
      if (precisionControl) {
        precisionControl.style.display = areHeaderControlsVisible
          ? "block"
          : "none";
      }

      // Toggle angle mode selector if in section 2
      if (angleModeSidebar) {
        const isSection2 = !document
          .getElementById("section1")
          ?.classList.contains("active");
        if (isSection2) {
          angleModeSidebar.style.display = areHeaderControlsVisible
            ? "block"
            : "none";
        }
      }

      headerControls.textContent = areHeaderControlsVisible ? "◀" : "▶";
    });
  }

  // Make panel draggable
  makeDraggable(panel, header);
}

/**
 * Make an element draggable by a handle
 * @param {HTMLElement} element - Element to drag
 * @param {HTMLElement} handle - Drag handle element
 */
function makeDraggable(element, handle) {
  let isDragging = false;
  let offsetX = 0;
  let offsetY = 0;

  handle.addEventListener("mousedown", (e) => {
    isDragging = true;
    const rect = element.getBoundingClientRect();
    offsetX = e.clientX - rect.left;
    offsetY = e.clientY - rect.top;
    handle.style.cursor = "grabbing";
  });

  document.addEventListener("mousemove", (e) => {
    if (!isDragging) return;

    element.style.left = e.clientX - offsetX + "px";
    element.style.top = e.clientY - offsetY + "px";
  });

  document.addEventListener("mouseup", () => {
    isDragging = false;
    handle.style.cursor = "grab";
  });
}

// Initialize panel UI
document.addEventListener("DOMContentLoaded", initUI);

// ============================================================================
// ANGLE MODE CALCULATIONS
// ============================================================================

/**
 * Calculate angle based on selected mode
 * @param {{x: number, y: number}} u - First vector
 * @param {{x: number, y: number}} v - Second vector
 * @returns {{rau: number, signedDeg: number, unsignedDeg: number, ccw: boolean}}
 */
function calculateAngleMode(u, v) {
  const uiState = getUIState();
  const section2 = AppState.section2;

  let p = RAUConverter.vectorToRAU(u, v);
  const ccwDirection = section2.ccw;
  const angleBetweenDeg = section2.angleBetweenDeg;

  // Bias mode: always going ccw/cw from u
  if (uiState.biasMode) {
    return {
      rau: p === 4 && Math.abs(angleBetweenDeg) === 0 ? 0 : p,
      signedDeg: -Math.abs(angleBetweenDeg),
      unsignedDeg: Math.abs(angleBetweenDeg),
      ccw: false,
    };
  }

  // Wrap mode: complement angle
  if (uiState.angleWrapMode) {
    p = ccwDirection ? p : 4 - p;
    const wrapped = 360 - Math.abs(angleBetweenDeg);
    return {
      rau: p === 0 && Math.abs(wrapped) === 360 ? 4 : p,
      signedDeg: ccwDirection || angleBetweenDeg === 0 ? -wrapped : wrapped,
      unsignedDeg: Math.min(Math.abs(angleBetweenDeg), wrapped),
      ccw: ccwDirection || angleBetweenDeg === 0 ? false : true,
    };
  }

  // Default mode: standard angle measurement
  if (uiState.defaultMode) {
    p = ccwDirection ? 4 - p : p;
    return {
      rau: p === 4 && Math.abs(angleBetweenDeg) === 0 ? 0 : p,
      signedDeg: angleBetweenDeg * (ccwDirection ? 1 : -1),
      unsignedDeg: Math.abs(angleBetweenDeg),
      ccw: ccwDirection,
    };
  }

  // Fallback
  return {
    rau: p === 4 && Math.abs(angleBetweenDeg) === 0 ? 0 : ccwDirection ? 4 - p : p,
    signedDeg: angleBetweenDeg * (ccwDirection ? 1 : -1),
    unsignedDeg: Math.abs(angleBetweenDeg),
    ccw: ccwDirection,
  };
}

// ============================================================================
// RESULTS DISPLAY
// ============================================================================

/**
 * Update results display based on current section
 */
function updateResultsDisplay() {
  const results = document.getElementById("resultsContent");
  if (!results) return;

  const section1 = document.getElementById("section1");
  const isSection1 = section1?.classList.contains("active");

  if (isSection1) {
    displaySection1Results(results);
  } else {
    displaySection2Results(results);
  }
}

/**
 * Display results for Section 1 (Simple RAU)
 * @param {HTMLElement} resultsElement - Results container
 */
/**
 * Wrap the last character of a formatted number in a flagged span if its
 * true residual error (vs an exact reference) is large enough that the
 * current display precision could plausibly round it either way — i.e.
 * the error is >= half a unit in the last displayed place. This doesn't
 * mean the digit shown is wrong; it means don't fully trust it being
 * "exact" just because it renders cleanly (see the t=1/90 case: computed
 * radian rounds to the same 0.017453 as the true value purely by
 * coincidence of where the rounding boundary falls, while the actual
 * residual error is ~5e-7 — comparable to the flagging threshold at
 * precision=6).
 * @param {number} computed - The RAU-library value actually displayed
 * @param {number} reference - Exact reference (e.g. Math.sin of the
 *   true target angle), or undefined/NaN to skip flagging entirely
 * @param {number} precision - Current display precision (decimal places)
 * @returns {string} Plain formatted string, or one with a trailing
 *   `<span class="rounded-risk">` around the last character
 */
function formatFlagged(computed, reference, precision) {
  const str = formatValue(computed, precision);
  if (typeof reference !== 'number' || !isFinite(reference)) return str;
  if (!/\d$/.test(str)) return str; // guards "—" and similar non-numeric renders
  const err = Math.abs(computed - reference);
  const halfULP = 0.5 * Math.pow(10, -precision);
  if (err < halfULP) return str;
  const last = str.slice(-1);
  const rest = str.slice(0, -1);
  const title = 'differs from the exact target by ' + err.toExponential(2) +
    ' — may not round the same way at every input, even though it matches here';
  return rest + '<span class="rounded-risk" title="' + title + '">' + last + '</span>';
}

/**
 * Exact reference values for the RAW (un-warped) target angle — what
 * warp mode is trying to approximate. Computed via native Math.sin/cos/
 * tan, which are effectively exact in double precision, so any gap
 * between these and the RAU library's output is genuine approximation
 * error, not reference error.
 * @param {number} rawPhase - The raw, un-warped RAU phase
 */
function exactAngleReference(rawPhase) {
  const trueAngle = rawPhase * (Math.PI / 2); // 1 RAU = pi/2 rad, exactly
  return {
    radian: trueAngle,
    sin: Math.sin(trueAngle),
    cos: Math.cos(trueAngle),
    tan: Math.tan(trueAngle)
  };
}

function displaySection1Results(resultsElement) {
  const rawPhase = AppState.section1.phase;

  // Display-only warp: shares the same toggle (and the same
  // RAU_WARP/applyDisplayWarp transform from geom.js) as the red line
  // in vectorDraw.js and the protractor tick overlay in protractor.js,
  // so all surfaces always agree on which mode is active.
  const uiState = getUIState();
  const mode = (uiState && uiState.paramMode) || 'linear';
  const precision = (uiState && typeof uiState.precision === 'number') ? uiState.precision : 6;

  function block(phase) {
    const rs = radicalSine(phase);
    const rc = radicalCosine(phase);
    const rt = radicalTan(phase);
    const radian = rauToRad(phase);
    const degrees = radian * (180 / Math.PI);
    const tanDisplay = Math.abs(rt) > 1e6 ? "undefined" : formatValue(rt);
    return { phase, rs, rc, rt, radian, degrees, tanDisplay };
  }

  if (mode === 'dual') {
    const lin = block(rawPhase);
    const warp = block(applyDisplayWarp(rawPhase, true));
    const deltaDeg = warp.degrees - lin.degrees;
    // Only the WARPED block is an approximation of anything — linear
    // mode is exact-by-construction (it's the definition, not a fit to
    // a target), so it's never flagged.
    const ref = exactAngleReference(rawPhase);
    const warpTanStr = warp.tanDisplay === 'undefined' ? 'undefined' : formatFlagged(warp.rt, ref.tan, precision);

    resultsElement.innerHTML = `Mode = dual (linear vs warped)
raw t = ${formatValue(rawPhase)}
_______________________________
LINEAR   RAU=${formatValue(lin.phase)}  ${lin.degrees.toFixed(5)}°
  sin=${formatValue(lin.rs)} cos=${formatValue(lin.rc)} tan=${lin.tanDisplay}
WARPED   RAU=${formatValue(warp.phase)}  ${warp.degrees.toFixed(5)}°
  sin=${formatFlagged(warp.rs, ref.sin, precision)} cos=${formatFlagged(warp.rc, ref.cos, precision)} tan=${warpTanStr}
_______________________________
Δ angle (warp - linear) = ${(deltaDeg >= 0 ? '+' : '')}${deltaDeg.toFixed(5)}°`;
    return;
  }

  const useWarp = mode === 'warp';
  const b = block(applyDisplayWarp(rawPhase, useWarp));

  const modeLine = useWarp
    ? `Mode = warped t  (raw t = ${formatValue(rawPhase)})\n`
    : `Mode = linear t  (raw, uncorrected)\n`;

  if (useWarp) {
    const ref = exactAngleReference(rawPhase);
    const tanStr = b.tanDisplay === 'undefined' ? 'undefined' : formatFlagged(b.rt, ref.tan, precision);
    resultsElement.innerHTML = `${modeLine}RAU Phase = ${formatValue(b.phase)}
Radian = ${formatFlagged(b.radian, ref.radian, precision)} (${b.degrees.toFixed(5)}°)
_______________________________
tan(θ) = ${tanStr}
sin(θ) = ${formatFlagged(b.rs, ref.sin, precision)}
cos(θ) = ${formatFlagged(b.rc, ref.cos, precision)}`;
  } else {
    // Linear mode: nothing to flag, it isn't approximating anything
    resultsElement.textContent = `${modeLine}RAU Phase = ${formatValue(b.phase)}
Radian = ${formatValue(b.radian)} (${b.degrees.toFixed(5)}°)
_______________________________
tan(θ) = ${b.tanDisplay}
sin(θ) = ${formatValue(b.rs)}
cos(θ) = ${formatValue(b.rc)}`;
  }
}

/**
 * Display results for Section 2 (Vector comparison)
 * @param {HTMLElement} resultsElement - Results container
 */
function displaySection2Results(resultsElement) {
  const angleMode = Controls.angleMode.value;

  if (angleMode === "between") {
    displayBetweenMode(resultsElement);
  } else {
    displayIndividualMode(resultsElement);
  }
}

/**
 * Display angle between two vectors (CORRECTED)
 * @param {HTMLElement} resultsElement - Results container
 */
function displayBetweenMode(resultsElement) {
  const u = AppState.section2.u;
  const v = AppState.section2.v;

  const uMag = Math.hypot(u.x, u.y);
  const vMag = Math.hypot(v.x, v.y);
  const cross = u.x * v.y - u.y * v.x;
  const dot = u.x * v.x + u.y * v.y;

  const angleData = calculateAngleMode(u, v);

  const rs = radicalSine(angleData.rau);
  const rc = radicalCosine(angleData.rau);
  const rt = radicalTan(angleData.rau);
  const rad = rauToRad(angleData.rau);

  const tanDisplay = Math.abs(rt) > 1e6 ? "undefined" : formatValue(rt);
  const fmt = (n) => n.toFixed(5).padStart(8);

  // Demonstrates rauInvpolyf: angleData.rau's fractional part is the
  // EXACT chord ratio w (from the cross/dot formula above, no warp
  // involved). Running it through rauInvpolyf recovers the approximate
  // "uniform angle fraction" t directly in RAU units — rauInpolyf
  // already does the radian->RAU (x2/pi) conversion internally, so
  // nothing further needs converting on this side.
  //
  // For the "true t" reference to compare against, we don't need a
  // radian step either: these vectors' angle was set directly in
  // degrees (AppState.section2.angleBetweenDeg, unrounded — NOT the
  // angleBetween display variable above, which is rounded to 2dp and
  // too coarse to check a ~1e-7-scale residual against), so true t is
  // just degrees/90. No trig call anywhere in this reference value.
  const localQ = Math.floor(angleData.rau);
  const localW = angleData.rau - localQ;
  const recoveredT = rauInvpolyf(localW);
  // NOTE: this assumes the simple/default angle mode, where
  // angleData.rau's fractional part lines up directly with
  // angleBetweenDeg/90. bias/wrap mode apply extra transforms to
  // angleData.rau (see calculateAngleMode above) that this quick
  // comparison doesn't account for — fine for the illustrative default
  // case, not a general-purpose check across all three angle modes.
  const trueT = AppState.section2.angleBetweenDeg / 90;

  // FIX: Use higher precision for angle calculations
  // Round to avoid floating-point artifacts (0.25° or 0.5° errors)
  const signedAngleRounded = Math.round(angleData.signedDeg * 100) / 100;
  const unsignedAngleRounded = Math.round(angleData.unsignedDeg * 100) / 100;

  // Calculate angle between with proper rounding
  const angleBetween =
    Math.abs(signedAngleRounded) > Math.abs(unsignedAngleRounded)
      ? Math.round((360 - unsignedAngleRounded) * 100) / 100
      : unsignedAngleRounded;
  const uy =
    u.y === 0 ? fmt(0) : u.y < 0 ? `+${fmt(Math.abs(u.y))}` : `-${fmt(u.y)}`;
  const vy =
    v.y === 0 ? fmt(0) : v.y < 0 ? `+${fmt(Math.abs(v.y))}` : `-${fmt(v.y)}`;
  const crs =
    cross === 0
      ? fmt(0)
      : cross < 0
        ? `+${fmt(Math.abs(cross))}`
        : `-${fmt(cross)}`;
  resultsElement.textContent = `Vector u = ${fmt(u.x)}, ${uy}
  |u| = ${fmt(uMag)}
Vector v = ${fmt(v.x)}, ${vy}
  |v| = ${fmt(vMag)}
Dot product = ${fmt(dot)}
Cross product = ${crs}
_______________________________
Signed angle (u→v) = ${signedAngleRounded.toFixed(5)}° ${angleData.ccw ? "(CCW)" : "(CW)"}
Angle between = ${angleBetween.toFixed(2)}°
_______________________________
RAU Phase = ${formatValue(angleData.rau)}
Radian = ${formatValue(rad)}
_______________________________
tan(θ) = ${tanDisplay}
sin(θ) = ${formatValue(rs)}
cos(θ) = ${formatValue(rc)}
_______________________________
Recovered t (rau_invpolyf) = ${formatValue(recoveredT)}
  true t (exact)           = ${formatValue(trueT)}  
  (diff: ${(recoveredT - trueT).toExponential(2)})`;
}

/**
 * Display individual vector angles (CORRECTED)
 * @param {HTMLElement} resultsElement - Results container
 */
function displayIndividualMode(resultsElement) {
  const u = AppState.section2.u;
  const v = AppState.section2.v;

  const uMag = Math.hypot(u.x, u.y);
  const vMag = Math.hypot(v.x, v.y);
  const cross = u.x * v.y - u.y * v.x;
  const dot = u.x * v.x + u.y * v.y;

  const refVec = { x: 1, y: 0 };

  const uPhase = RAUConverter.vectorToRAU(u, refVec);
  const vPhase = RAUConverter.vectorToRAU(v, refVec);

  const uSin = radicalSine(uPhase);
  const uCos = radicalCosine(uPhase);
  const vSin = radicalSine(vPhase);
  const vCos = radicalCosine(vPhase);

  // FIX: Round angles to avoid floating-point artifacts
  const uAngle = Math.round(AppState.section2.uAngle * 100) / 100;
  const vAngle = Math.round(AppState.section2.vAngle * 100) / 100;

  const fmt = (n) => n.toFixed(3).padStart(8);
  const uy =
    u.y === 0 ? fmt(0) : u.y < 0 ? `+${fmt(Math.abs(u.y))}` : `-${fmt(u.y)}`;
  const vy =
    v.y === 0 ? fmt(0) : v.y < 0 ? `+${fmt(Math.abs(v.y))}` : `-${fmt(v.y)}`;
  const crs =
    cross === 0
      ? fmt(0)
      : cross < 0
        ? `+${fmt(Math.abs(cross))}`
        : `-${fmt(cross)}`;
  resultsElement.textContent = `Vector u:
  Components = ${fmt(u.x)}, ${uy}
  Magnitude = ${fmt(uMag)}
  _______________________________
  Angle from +x = ${uAngle.toFixed(2)}° (CCW)
  RAU Phase = ${formatValue(uPhase)}
  _______________________________
  rsin(u) = ${formatValue(uSin)}
  rcos(u) = ${formatValue(uCos)}

Vector v:
  Components = ${fmt(v.x)}, ${vy}
  Magnitude = ${fmt(vMag)}
  _______________________________
  Angle from +x = ${vAngle.toFixed(2)}° (CCW)
  RAU Phase = ${formatValue(vPhase)}
  _______________________________
  rsin(v) = ${formatValue(vSin)}
  rcos(v) = ${formatValue(vCos)}

Dot product = ${fmt(dot)}
Cross product = ${crs}`;
}
// Make function globally available
window.updateResultsDisplay = updateResultsDisplay;
