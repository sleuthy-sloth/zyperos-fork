/* A handheld from site/devices.json, built in Blender by its
 * tools/build-<id>-model.py: the Pixel 2 unless the caller names another.
 * The GLB contains the product geometry and PBR materials. Only the display
 * texture, studio lighting and rotation change here. A slow turntable shows
 * the whole product, and pauses whenever the visitor takes control.
 * ZyperOS Installer runs this same file (installer/tools/design-files.py
 * copies it): one view there shows each handheld in turn (show()), and turns the
 * small one in its side at fewer frames (setFrameRate()).
 */
import * as THREE from "three";
import { GLTFLoader } from "three/addons/loaders/GLTFLoader.js";
import { RoomEnvironment } from "three/addons/environments/RoomEnvironment.js";

// The Pixel 2, for a caller that names no handheld (Player 2's). mk/site.sh
// versions this address; keep it literal. The page's own handhelds come with
// their versioned addresses from the list.
const PIXEL2 = { glb: "./models/pixel2.glb", shots: ["img/systems.png", "img/shelf-n64.png", "img/theme.png", "img/mp4.png", "img/menu.png"] };
const REST = { pitch: 0, yaw: -0.28, roll: 0 };
// The camera is this many times the handheld's longest side away from its
// middle, as the launcher's own drawing of it (src/tourdevice.c, EYE_LONG;
// DESIGN.md 11.10): a mild perspective, so a turned handheld's near side is
// larger than its far side, as the eye sees it
const EYE_LONG = 3.7;

// glb and shots: the handheld's model and the screens it cycles through, as
// addresses from the page. frameMm: its poster's frame height in
// millimetres, so the model stands as tall in its canvas as on its poster.
// studio: how much the studio's reflections give its materials (env, the
// scene's environment strength), and a tone on their colours, so the model
// sits near its poster and its maker's colour (site/devices.json).
export async function mount(canvas, { motionAllowed = () => true, screenSource = null, turntable = true, interactive = true, pose = REST, glb = PIXEL2.glb, shots = PIXEL2.shots, frameMm = null, studio = {} } = {}) {
	const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, alpha: true });
	renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
	renderer.toneMapping = THREE.ACESFilmicToneMapping;
	renderer.toneMappingExposure = 1.15;
	const scene = new THREE.Scene();
	const room = new RoomEnvironment();
	// three.js r183 lowered the room by 3.5 (RoomEnvironment's position.y),
	// and with it the softbox and strips below, which are in the room: each
	// handheld's studio (site/devices.json) is set for the room where it was
	// before, with the light above at its old height
	room.position.y = 0;
	// A broad softbox behind the viewer: what a metal face mirrors back, so
	// the face shows its colour with a clean gradient, not the room's grey.
	// Each handheld sets its brightness (studio.softbox), so it is kept to set
	// again when another one is shown
	const softbox = new THREE.Mesh(new THREE.PlaneGeometry(16, 7), new THREE.MeshBasicMaterial({ color: 0xffffff, side: THREE.DoubleSide }));
	softbox.position.set(0, 1.5, 9); softbox.lookAt(0, 0, 0); room.add(softbox);
	const strip = new THREE.Mesh(new THREE.PlaneGeometry(2, 10), new THREE.MeshBasicMaterial({ color: 0xffffff, side: THREE.DoubleSide }));
	strip.material.color.multiplyScalar(4);
	strip.position.set(-4, 3, 5); strip.lookAt(0, 0, 0); room.add(strip);
	// A narrow reflection moves across the metal as the product turns.
	// The studio itself stays still: no flashing lights or travelling spotlight.
	const rimStrip = new THREE.Mesh(new THREE.PlaneGeometry(0.8, 8), new THREE.MeshBasicMaterial({ color: 0xf5ffe9, side: THREE.DoubleSide }));
	rimStrip.material.color.multiplyScalar(2.5);
	rimStrip.position.set(4, 2, -3); rimStrip.lookAt(0, 0, 0); room.add(rimStrip);
	const pmrem = new THREE.PMREMGenerator(renderer);
	// The studio's reflections for a softbox this bright, made once each
	const environments = new Map();
	function environmentFor(look) {
		const bright = look.softbox ?? 1.6;
		if (!environments.has(bright)) {
			softbox.material.color.setRGB(1, 1, 1).multiplyScalar(bright);
			environments.set(bright, pmrem.fromScene(room, 0.04));
		}
		return environments.get(bright);
	}
	function disposeStudio() {
		environments.forEach(environment => environment.dispose());
		pmrem.dispose(); room.dispose(); renderer.dispose();
	}
	const key = new THREE.DirectionalLight(0xffffff, 2.1);
	key.position.set(-3, 4, 5); scene.add(key);
	const fill = new THREE.DirectionalLight(0xf1f6ff, 0.8);
	fill.position.set(4, 1, 2); scene.add(fill);
	const rim = new THREE.DirectionalLight(0xf5ffe9, 0.85);
	rim.position.set(3, 2, -4); scene.add(rim);
	// fit() places it and sets how wide it sees, for the canvas's shape
	const camera = new THREE.PerspectiveCamera(20, 1, 1, 10);

	async function loadImage(path) {
		const image = new Image();
		image.src = new URL(`./${path}`, import.meta.url).href;
		try { await image.decode(); return image; } catch { return null; }
	}
	// A handheld made ready to show: its model centred, scaled and lit, and
	// its screen. Each one is made once in this view, so show() can bring it
	// back without loading it again, in the same renderer.
	async function make({ glb, shots = [], frameMm = null, studio: look = {} }) {
		const model = (await new GLTFLoader().loadAsync(new URL(glb, import.meta.url).href)).scene;
		// Centre the whole physical product, including buttons and shoulders.
		const bounds = new THREE.Box3().setFromObject(model);
		const centre = bounds.getCenter(new THREE.Vector3());
		const height = bounds.getSize(new THREE.Vector3()).y;
		// How wide it is for its height: a wide handheld (the Smart Pro) is framed
		// by its width when no frame is given. Its longest side sets how far
		// the camera stands
		const wide = bounds.getSize(new THREE.Vector3()).x / height;
		const long = Math.max(1, wide);
		model.scale.multiplyScalar(1 / height);
		model.position.copy(centre).multiplyScalar(-1 / height);
		model.traverse(obj => {
			if (obj.isMesh && obj.material) {
				const materials = Array.isArray(obj.material) ? obj.material : [obj.material];
				materials.forEach(m => {
					m.color?.multiplyScalar(look.tone ?? 1);
					// A clear coat mirrors the white studio over its colour: how much
					if (m.clearcoat !== undefined) m.clearcoat *= look.coat ?? 1;
				});
			}
		});

		// Named display mesh lets the physical model remain independent of OS art.
		// Its texture is a canvas of the screen's own shape (4:3, or the Smart
		// Pro's 16:9), and every picture is drawn into it whole, centred: a
		// picture of another shape keeps its own, with black beside it.
		const display = model.getObjectByName("Screen");
		let screenShape = 4 / 3;
		if (display) {
			display.geometry.computeBoundingBox();
			const size = display.geometry.boundingBox.getSize(new THREE.Vector3());
			if (size.x > 0 && size.y > 0) screenShape = size.x / size.y;
		}
		const screen = document.createElement("canvas");
		screen.width = 1024; screen.height = Math.round(1024 / screenShape);
		const context = screen.getContext("2d");
		const texture = new THREE.CanvasTexture(screen);
		texture.colorSpace = THREE.SRGBColorSpace;
		texture.flipY = false; // glTF UV convention
		texture.anisotropy = Math.min(8, renderer.capabilities.getMaxAnisotropy());
		if (screenSource) {
			context.imageSmoothingEnabled = false;
			texture.minFilter = THREE.NearestFilter;
			texture.magFilter = THREE.NearestFilter;
			texture.generateMipmaps = false;
		}
		if (display) {
			display.material.dispose();
			display.material = new THREE.MeshBasicMaterial({ map: texture, toneMapped: false });
		}
		const first = screenSource ? null : await loadImage(shots[0]);
		if ((!screenSource && !first) || (screenSource && !display)) throw new Error("Device screen could not load");
		return { model, heightMm: height * 1000, wide, long, frameMm, look, environment: environmentFor(look), screen, context, texture,
			shots, available: first ? [first] : [], warmed: false };
	}
	const made = new Map();
	function prepare(options) {
		if (!made.has(options.glb)) {
			const handheld = make(options);
			made.set(options.glb, handheld);
			handheld.catch(() => made.delete(options.glb));
		}
		return made.get(options.glb);
	}

	let current;
	try {
		current = await prepare({ glb, shots, frameMm, studio });
	} catch (error) {
		disposeStudio(); throw error;
	}
	scene.environment = current.environment.texture;
	scene.environmentIntensity = current.look.env ?? 1;
	const device = new THREE.Group();
	device.rotation.order = "YXZ";
	device.add(current.model); scene.add(device);
	device.rotation.set(pose.pitch ?? REST.pitch, pose.yaw ?? REST.yaw, pose.roll ?? REST.roll, "YXZ");
	let visible = false, renderDirty = true;
	function draw() {
		if (screenSource && (!visible || document.hidden)) return;
		renderer.render(scene, camera); renderDirty = false;
	}
	function fit() {
		const w = canvas.clientWidth, h = canvas.clientHeight;
		if (!w || !h) return;
		renderer.setSize(w, h, false);
		const aspect = w / h, wide = current.wide;
		// Fixed framing keeps the upright product centred during rotation.
		const halfHeight = current.frameMm ? current.frameMm / current.heightMm / 2
			: screenSource ? Math.max(0.56, 0.45 / aspect, 0.55 * wide / aspect) : Math.max(0.64, 0.55 / aspect, 0.6 * wide / aspect);
		// The camera EYE_LONG of its longest sides away, seeing halfHeight up
		// and down at its middle: the frame there is the poster's, its near
		// side larger and its far side smaller
		const eye = EYE_LONG * current.long;
		camera.position.set(0, 0, eye);
		camera.fov = 2 * Math.atan(halfHeight / eye) * 180 / Math.PI;
		camera.aspect = aspect;
		camera.near = eye - current.long; camera.far = eye + current.long;
		camera.updateProjectionMatrix(); renderDirty = true; draw();
	}

	function drawWhole(picture, w, h) {
		const { screen, context } = current;
		context.fillStyle = "#090c0c"; context.fillRect(0, 0, screen.width, screen.height);
		const scale = Math.min(screen.width / w, screen.height / h);
		context.drawImage(picture, (screen.width - w * scale) / 2, (screen.height - h * scale) / 2, w * scale, h * scale);
	}
	let shot = 0;
	function showShot() {
		const available = current.available;
		if (screenSource) drawWhole(screenSource, screenSource.width, screenSource.height);
		else if (available.length) {
			const picture = available[shot % available.length];
			drawWhole(picture, picture.naturalWidth, picture.naturalHeight);
		}
		current.texture.needsUpdate = true; renderDirty = true; draw();
	}

	let drag = null, frame = 0, lastTime = null;
	// The least time between two frames of the turn, in milliseconds: none
	// (every frame the display draws) unless setFrameRate() asks for fewer.
	// Between two such frames a timer waits, so the page draws nothing
	let interval = 0, timer = 0;
	let hovered = matchMedia("(hover: hover)").matches && canvas.matches(":hover");
	let ramp = 0, tilt = 0, screenTime = 0;
	const reduce = matchMedia("(prefers-reduced-motion: reduce)");
	function canAnimate() {
		return turntable && visible && !document.hidden && !reduce.matches && motionAllowed()
			&& !hovered && !drag && !canvas.matches(":focus-visible");
	}
	function stopMotion() {
		cancelAnimationFrame(frame); frame = 0;
		clearTimeout(timer); timer = 0;
		lastTime = null; ramp = 0;
	}
	function next() {
		if (!interval) { frame = requestAnimationFrame(animate); return; }
		timer = setTimeout(() => { timer = 0; frame = requestAnimationFrame(animate); }, interval - 4);
	}
	function animate(now) {
		frame = 0;
		if (!canAnimate()) { stopMotion(); return; }
		// Reset time at every restart; a suspended tab must never catch up.
		const dt = lastTime === null ? 0 : Math.max(0, Math.min((now - lastTime) / 1000, 0.05));
		lastTime = now;
		ramp = Math.min(1, ramp + dt / 1.6);
		const speed = ramp * ramp * (3 - 2 * ramp);
		device.rotation.y += (Math.PI * 2 / 42) * speed * dt;
		// The first turn adds a small studio tilt. Manual input ends this step.
		if (tilt < 1) {
			tilt = Math.min(1, tilt + dt / 1.4);
			const ease = tilt * tilt * (3 - 2 * tilt);
			device.rotation.x = REST.pitch + 0.07 * ease;
			device.rotation.z = REST.roll - 0.025 * ease;
		}
		if (current.available.length > 1) screenTime += dt;
		if (screenTime >= 4) {
			screenTime %= 4; shot++; showShot();
		} else draw();
		next();
	}
	function schedule() {
		if (screenSource && renderDirty) draw();
		if (!canAnimate()) { stopMotion(); return; }
		if (!frame && !timer) frame = requestAnimationFrame(animate);
	}
	if (interactive) {
		canvas.addEventListener("pointerenter", event => {
			if (event.pointerType === "touch") return;
			hovered = true; schedule();
		});
		canvas.addEventListener("pointerleave", event => {
			if (event.pointerType === "touch") return;
			hovered = false; schedule();
		});
		canvas.addEventListener("pointerdown", event => {
			if (event.button !== 0) return;
			tilt = 1;
			drag = { x: event.clientX, y: event.clientY, pitch: device.rotation.x, yaw: device.rotation.y, id: event.pointerId, type: event.pointerType };
			schedule();
			canvas.setPointerCapture(event.pointerId);
		});
		canvas.addEventListener("pointermove", event => {
			if (!drag || event.pointerId !== drag.id) return;
			device.rotation.y = drag.yaw + (event.clientX - drag.x) * 0.009;
			if (event.pointerType === "mouse") device.rotation.x = Math.max(-0.65, Math.min(0.65, drag.pitch + (event.clientY - drag.y) * 0.006));
			draw();
		});
		const end = event => {
			if (drag?.id !== event.pointerId) return;
			if (drag.type !== "touch") {
				const bounds = canvas.getBoundingClientRect();
				hovered = event.clientX >= bounds.left && event.clientX <= bounds.right
					&& event.clientY >= bounds.top && event.clientY <= bounds.bottom;
			}
			drag = null; schedule();
		};
		canvas.addEventListener("pointerup", end);
		canvas.addEventListener("pointercancel", end);
		canvas.addEventListener("lostpointercapture", end);
		canvas.addEventListener("focus", schedule);
		canvas.addEventListener("blur", schedule);
		canvas.addEventListener("keydown", event => {
			schedule();
			if (event.key === "ArrowLeft") device.rotation.y -= 0.12;
			else if (event.key === "ArrowRight") device.rotation.y += 0.12;
			else return;
			tilt = 1; event.preventDefault(); draw();
		});
	}
	new IntersectionObserver(entries => {
		visible = entries[entries.length - 1].isIntersecting; schedule();
	}).observe(canvas);
	document.addEventListener("visibilitychange", schedule);
	reduce.addEventListener("change", schedule);
	document.addEventListener("zyperos-motion", schedule);
	new ResizeObserver(fit).observe(canvas);
	// The first screen is enough to reveal the product. Warm the small tour
	// afterwards, without delaying the model or downloading the old full gallery.
	function warm(handheld) {
		if (screenSource || handheld.warmed) return;
		handheld.warmed = true;
		Promise.all(handheld.shots.slice(1).map(loadImage)).then(images => {
			handheld.available.push(...images.filter(Boolean)); schedule();
		});
	}
	fit(); showShot(); warm(current);
	// A live display owns its frame timing. Static game models never need an
	// independent animation loop; the caller updates after drawing its canvas.
	// A handheld that stops turning goes back to its rest pose, the poster's,
	// and its first screen: gently, unless motion is off
	let restFrame = 0;
	function toRest() {
		cancelAnimationFrame(restFrame);
		const from = device.rotation.clone();
		const yaw = pose.yaw ?? REST.yaw;
		const to = { x: pose.pitch ?? REST.pitch, z: pose.roll ?? REST.roll,
			y: yaw + Math.round((from.y - yaw) / (Math.PI * 2)) * Math.PI * 2 };
		tilt = 0; screenTime = 0;
		if (shot % (current.available.length || 1)) { shot = 0; showShot(); }
		if (reduce.matches || !motionAllowed()) { device.rotation.set(to.x, to.y, to.z, "YXZ"); draw(); return; }
		const start = performance.now();
		const step = now => {
			if (drag) return;
			const t = Math.min(1, (now - start) / 700), e = 1 - (1 - t) ** 3;
			device.rotation.set(from.x + (to.x - from.x) * e, from.y + (to.y - from.y) * e, from.z + (to.z - from.z) * e, "YXZ");
			draw();
			if (t < 1) restFrame = requestAnimationFrame(step);
		};
		restFrame = requestAnimationFrame(step);
	}
	// At most this many frames a second of the turn, or 0 for every frame the
	// display draws: a small model the page doesn't look at needs fewer
	function setFrameRate(fps) {
		interval = fps > 0 ? 1000 / fps : 0;
	}
	function setTurntable(on) {
		if (on === turntable) return;
		turntable = on;
		if (!on) { stopMotion(); toRest(); } else { cancelAnimationFrame(restFrame); schedule(); }
	}
	// Another handheld in this view ({glb, shots, frameMm, studio}, as
	// mount() takes them), in the same renderer: made the first time, kept,
	// and swapped in at its rest pose and first screen. The one on show stays
	// until the new one is ready, and the last call wins. True once it shows;
	// a model that can't load leaves the one on show and throws.
	let asked = 0;
	async function show(options) {
		const ask = ++asked;
		const next = await prepare(options);
		if (ask !== asked) return false;
		if (next === current) return true;
		cancelAnimationFrame(restFrame);
		device.remove(current.model);
		current = next;
		device.add(current.model);
		scene.environment = current.environment.texture;
		scene.environmentIntensity = current.look.env ?? 1;
		device.rotation.set(pose.pitch ?? REST.pitch, pose.yaw ?? REST.yaw, pose.roll ?? REST.roll, "YXZ");
		tilt = 0; ramp = 0; lastTime = null; screenTime = 0; shot = 0;
		fit(); showShot(); warm(current); schedule();
		return true;
	}
	// Make a handheld ahead of its show(), so it swaps in at once
	function preload(options) { prepare(options).catch(() => {}); }
	return Object.freeze({ updateScreen: showShot, setTurntable, setFrameRate, show, preload });
}
