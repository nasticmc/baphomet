"""Optional integration tests with Playwright, system Chromium and the local mock."""
import hashlib
import importlib.util
from pathlib import Path
import runpy
import shutil
import tempfile
import sys
import threading
import unittest

try:
    from playwright.sync_api import sync_playwright
except ImportError:
    sync_playwright = None


@unittest.skipUnless(sync_playwright and shutil.which("chromium"), "requires Playwright and Chromium")
class CompanionBrowserTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tools = Path(__file__).resolve().parents[1] / "tools"
        spec = importlib.util.spec_from_file_location("companion", tools / "companion-panel-mock.py")
        mock = importlib.util.module_from_spec(spec)
        sys.path.insert(0, str(tools))
        try:
            spec.loader.exec_module(mock)
        finally:
            sys.path.pop(0)
        # Exercise the exact HTML/JS bundled on the radio, including script compaction.
        generator = runpy.run_path(str(tools / "build-companion-panel.py"))
        bundled = generator["stored_pages"](generator["OUT"].read_text())
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        mock.PAGES = Path(folder.name)
        for name, filename in generator["PAGES"]:
            if str(filename).endswith(".html"):
                (mock.PAGES / filename).write_bytes(bundled[name])
        server = mock.ThreadingHTTPServer(("127.0.0.1", 0), mock.Handler)
        cls.addClassCleanup(server.server_close)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        cls.addClassCleanup(server.shutdown)
        cls.base = f"http://127.0.0.1:{server.server_port}"
        cls.build = mock.BUILD
        cls.mock = mock
        pw = sync_playwright().start()
        cls.addClassCleanup(pw.stop)
        cls.browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        cls.addClassCleanup(cls.browser.close)

    def test_update_on_plain_http(self):
        for touch in (False, True):
            with self.subTest(touch=touch):
                self.check_update(touch)

    def check_update(self, touch):
        page = self.browser.new_page(has_touch=touch, viewport={"width": 375 if touch else 1280, "height": 800})
        self.addCleanup(page.close)
        page.set_default_timeout(20000)
        page.on("dialog", lambda dialog: dialog.accept())
        click = page.tap if touch else page.click
        image = b"\xe9" + bytes(120000)
        digest = hashlib.sha256(image).hexdigest()
        name = f"baphomet-{self.build}.bin"
        asset = dict(name=name, digest="sha256:" + digest, size=len(image))
        release = dict(tag_name="v999.0.0-1.19.0", assets=[asset])
        payload = image[:-1] + b"!"
        requests, uploads = [], []

        def route(request_route):
            request = request_route.request
            # A real LAN device has no secure context. Loopback would mask that.
            if request.url.startswith("http://node.test/"):
                if request.url.endswith("/api/firmware-update"):
                    uploads.append(request.headers)
                response = request_route.fetch(url=request.url.replace("http://node.test", self.base))
                return request_route.fulfill(response=response)
            requests.append(request.headers)
            cors = {"access-control-allow-origin": "*"}
            if request.url == "https://api.github.com/repos/nasticmc/baphomet/releases/latest":
                return request_route.fulfill(json=release, headers=cors)
            if request.url == f"https://raw.githubusercontent.com/nasticmc/baphomet/ota/{name}?sha256={digest}":
                return request_route.fulfill(body=payload, headers=cors)
            return request_route.abort()

        page.route("**/*", route)
        page.goto("http://node.test/")
        click("#tabSettings")
        self.assertFalse(page.evaluate("isSecureContext"))
        click("#fwInstall")
        page.get_by_text("Download or verification failed.", exact=False).wait_for()
        self.assertFalse(uploads)
        for bad, message in [(dict(asset, name=name.replace(".bin", "-merged.bin")), "No verified"),
                             (dict(asset, size=9000000), "exceeds")]:
            release["assets"] = [bad]
            click("#fwCheck")
            page.get_by_text(message, exact=False).wait_for()
            self.assertFalse(page.is_visible("#fwInstall"))
        release["assets"] = [asset]
        payload = image
        click("#fwCheck")
        click("#fwInstall")
        page.get_by_text("Installed. Waiting", exact=False).wait_for()
        self.assertEqual(len(uploads), 1)
        self.assertEqual(uploads[0]["x-firmware-sha256"], digest)
        self.assertEqual(uploads[0]["x-firmware-build"], self.build)
        self.assertTrue(all("x-auth-token" not in h and "referer" not in h for h in requests))
        page.close()

    def test_drafts_and_background_reads(self):
        for touch in (False, True):
            with self.subTest(touch=touch):
                page = self.browser.new_page(has_touch=touch, is_mobile=touch,
                                             viewport={"width": 375 if touch else 1200, "height": 790})
                self.addCleanup(page.close)
                page.set_default_timeout(12000)
                page.route("https://**/*", lambda route: route.abort())
                click = page.tap if touch else page.click
                page.goto(self.base + "/")
                click('.conv[data-key="c:0"]')
                page.fill("#text", "First draft")
                self.assertEqual(page.locator("#tabTimeline").count(), 0)
                page.fill("#findMessage", "nonexistent-needle")
                self.assertIn("No matching messages", page.inner_text("#msgs"))
                page.fill("#findMessage", "")
                click("#count")
                self.assertEqual(page.input_value("#largeInput"), "First draft")
                page.fill("#largeInput", "Edited in big bubble")
                click('#sheet button:text-is("Close")')
                self.assertEqual(page.input_value("#text"), "Edited in big bubble")
                click("#tabContacts")
                click('.contact:has-text("Alice") button:text-is("Message")')
                click("#tabSettings")
                page.fill("#setName", "Unsaved name")
                page.locator("#setName").blur()
                click("#tabSettings")
                incoming = "While in settings " + str(touch)
                with self.mock.lock:
                    key = self.mock.CONTACTS[0]["key"]
                    msg = self.mock.add(peer=key, name="Alice", text=incoming)
                page.locator("#msgs .text").filter(has_text=incoming).first.wait_for(state="attached")
                self.assertLess(self.mock.dev["reads"]["d"].get(key[:16], 0), msg["seq"])
                self.assertEqual(page.input_value("#setName"), "Unsaved name")
                with page.expect_response(lambda r: "op=read&" in r.url):
                    click("#tabChats")
                self.assertEqual(self.mock.dev["reads"]["d"][key[:16]], msg["seq"])
                page.close()

    def test_page_is_kept_by_the_browser(self):
        context = self.browser.new_context()
        self.addCleanup(context.close)
        page = context.new_page()
        first = context.request.get(self.base + "/app")
        self.assertEqual(first.headers["cache-control"], "no-cache")
        tag = first.headers["etag"]
        again = context.request.get(self.base + "/app", headers={"If-None-Match": tag})
        self.assertEqual((again.status, again.body()), (304, b""))
        self.assertEqual(context.request.get(self.base + "/app", headers={"If-None-Match": '"old"'}).status, 200)
        # the browser asks again by itself, and still shows the page (routes would turn its cache off)
        client = context.new_cdp_session(page)
        client.send("Network.enable")
        client.send("Network.setBlockedURLs", {"urls": ["https://*"]})
        page.goto(self.base + "/app")
        page.goto("about:blank")
        statuses = []
        client.on("Network.responseReceivedExtraInfo", lambda e: statuses.append(e["statusCode"]))
        page.goto(self.base + "/app")
        page.wait_for_selector('.conv[data-key="c:0"]')
        self.assertIn(304, statuses)

    def test_only_changes_to_the_open_chat_redraw_it(self):
        for touch in (False, True):
            with self.subTest(touch=touch):
                page = self.browser.new_page(has_touch=touch, is_mobile=touch,
                                             viewport={"width": 375 if touch else 1200, "height": 790})
                self.addCleanup(page.close)
                page.set_default_timeout(12000)
                errors = []
                page.on("pageerror", lambda e: errors.append(str(e)))
                page.route("https://**/*", lambda route: route.abort())
                click = page.tap if touch else page.click
                key = self.mock.CONTACTS[0]["key"]
                with self.mock.lock:
                    self.mock.add(ch=0, name="Alice", text="Already here")
                page.goto(self.base + "/")
                click('.conv[data-key="c:0"]')
                page.wait_for_selector("#msgs .text")
                page.evaluate("document.querySelector('#msgs .text').kept = true")
                kept = "!!document.querySelector('#msgs .text').kept"
                other, own = f"Elsewhere {touch}", f"Here {touch}"
                with self.mock.lock:
                    self.mock.add(peer=key, name="Alice", text=other)
                page.locator(".conv").filter(has_text=other).first.wait_for(state="attached")
                self.assertTrue(page.evaluate(kept))
                with self.mock.lock:
                    self.mock.add(ch=0, name="Alice", text=own)
                page.locator("#msgs .text").filter(has_text=own).wait_for()
                self.assertFalse(errors)
                page.close()

    def test_copy_reports_back(self):
        page = self.browser.new_page()
        self.addCleanup(page.close)
        page.set_default_timeout(8000)
        page.route("https://**/*", lambda route: route.abort())
        # a LAN device has no secure context, so no clipboard API
        page.route("http://node.test/**", lambda route: route.fulfill(
            response=route.fetch(url=route.request.url.replace("http://node.test", self.base))))
        page.goto("http://node.test/")
        page.click("#tabDiagnostics")
        page.wait_for_selector("#diagLog td")
        page.click("#diagCopy")
        page.get_by_text("copied", exact=False).first.wait_for()

    def test_diagnostics(self):
        for touch in (False, True):
            with self.subTest(touch=touch):
                page = self.browser.new_page(has_touch=touch, is_mobile=touch,
                    viewport={"width": 375 if touch else 1200, "height": 780})
                self.addCleanup(page.close)
                page.set_default_timeout(6500)
                errors, calls = [], []
                page.on("pageerror", lambda e: errors.append(str(e)))
                page.route("https://**/*", lambda route: route.abort())
                def respond(route):
                    calls.append(route.request.method)
                    if len(calls) == 3:
                        route.fulfill(status=503, json={"error": "Radio busy"})
                        return
                    snapshot = route.fetch().json()
                    snapshot.update(boot=1, uptime=100, rx=100, tx=50)
                    if len(calls) == 2:
                        snapshot.update(uptime=105, rx=102, tx=51)
                    if len(calls) == 4:
                        snapshot.update(boot=2, uptime=1, rx=0, tx=0, events=[], flags=3, noise=0)
                    route.fulfill(json=snapshot)
                page.route("**/api/farscape?op=diagnostics", respond)
                click = page.tap if touch else page.click
                page.goto(self.base + "/")
                page.wait_for_selector('.conv[data-key="c:0"]')
                self.assertFalse(calls)
                click("#tabDiagnostics")
                page.wait_for_selector("#diagLog td")
                self.assertIn("-7.5 dB", page.inner_text("#diagLog"))
                self.assertIn("Direct", page.inner_text("#diagLog"))
                self.assertTrue(page.is_hidden("#chats"))
                self.assertEqual(page.locator("header").evaluate("h=>h.scrollWidth<=h.clientWidth"), True)
                click("#diagRefresh")
                page.get_by_text("24.0 RX/min", exact=False).wait_for()
                click("#diagRefresh")
                page.get_by_text("Refresh failed", exact=False).wait_for()
                self.assertIn("-91 dBm", page.inner_text("#diagSummary"))
                click("#diagRefresh")
                page.get_by_text("No mesh packets", exact=False).wait_for()
                self.assertIn("Packet pool", page.inner_text("#diagWarnings"))
                self.assertIn("Collecting", page.inner_text("#diagRate"))
                self.assertNotIn("NaN", page.inner_text("#diagData"))
                click("#tabChats")
                self.assertTrue(page.is_hidden("#diagnostics"))
                self.assertEqual(calls, ["GET"]*4)
                self.assertFalse(errors)
                page.close()

    def test_aquarium_controls(self):
        for touch in (False, True):
            with self.subTest(touch=touch):
                with self.mock.lock:
                    self.mock.dev.pop("pet", None)
                page = self.browser.new_page(has_touch=touch, is_mobile=touch,
                                             viewport={"width": 375 if touch else 1200, "height": 790})
                self.addCleanup(page.close)
                page.set_default_timeout(7000)
                errors = []
                page.on("pageerror", lambda e: errors.append(str(e)))
                page.route("https://**/*", lambda route: route.abort())
                click = page.tap if touch else page.click
                page.goto(self.base + "/")
                page.wait_for_selector('.conv[data-key="c:0"]')
                with page.expect_response(lambda r: "op=pet" in r.url):
                    click("#tabAquarium")
                self.assertTrue(page.is_hidden("#settings"))
                self.assertEqual(page.get_attribute("#tabAquarium", "aria-pressed"), "true")
                self.assertEqual(page.locator('#settings #tank, a[href="/eink"]').count(), 0)
                click("#petPower")
                page.wait_for_selector("#reef")
                for group, size, animal, label in ((1,18,273,"Bug"),(2,43,554,"Kitsune"),(0,15,0,"Tropical fish")):
                    page.select_option("#animalSet",str(group))
                    self.assertEqual(page.locator("#animalKind option").count(),size+1)
                    page.select_option("#animalKind",str(animal))
                    click('[data-care="species"]')
                    page.locator("#petStage").filter(has_text=label).wait_for()
                    if animal:
                        self.assertEqual(len(self.mock.TILES[animal]),64)
                page.select_option("#petPart","eyes")
                with page.expect_response(lambda r: "action=eyes" in r.url):
                    click("#petTint")
                self.assertEqual(self.mock.dev["pet"]["genes"][2],8)
                for action, status in (("feed", "Food 80%"), ("clean", "Waste 0"),
                                       ("visit", "Visiting"), ("recall", "Returned")):
                    click(f'[data-care="{action}"]')
                    page.locator("#petBody").filter(has_text=status).wait_for()
                click("#petHost")
                page.locator("#petHost").filter(has_text="Close to visitors").wait_for()
                # A host receives an adult visitor while this settings page is open.
                with self.mock.lock:
                    self.mock.dev["pet"].update(age=420, stage="Adult", guest=1,
                                                 guestStage=2, canBreed=1)
                click('[data-care="clean"]')
                page.locator("#nest").filter(has_text="Ready to breed").wait_for()
                click('[data-care="breed"]')
                page.locator("#nest").filter(has_text="Egg ready").wait_for()
                self.assertTrue(page.is_disabled('[data-care="hatch"]'))
                self.assertTrue(page.is_disabled('[data-care="species"]'))
                click('[data-care="return"]')
                page.locator("#petStage").filter(has_text="Adult").wait_for()
                page.once("dialog", lambda dialog: dialog.dismiss())
                click('[data-care="hatch"]')
                self.assertEqual(self.mock.dev["pet"]["generation"], 1)
                page.once("dialog", lambda dialog: dialog.accept())
                click('[data-care="hatch"]')
                page.locator("#nest").filter(has_text="Generation 2").wait_for()
                click("#petPower")
                page.locator("#reef").wait_for(state="hidden")
                self.assertFalse(errors)
                page.close()

    def test_wifi_power(self):
        self.addCleanup(self.mock.dev.pop, "powerSave", None)
        page = self.browser.new_page()
        self.addCleanup(page.close)
        page.set_default_timeout(8000)
        page.route("https://**/*", lambda route: route.abort())
        page.goto(self.base + "/")
        page.click("#tabSettings")
        page.wait_for_function("document.querySelector('#wifiPower').value==='min'")
        for level in ("max", "none", "min"):
            with page.expect_response(lambda r: "op=wifi-power" in r.url):
                page.select_option("#wifiPower", level)
            self.assertEqual(self.mock.dev["powerSave"], level)
            page.reload()
            page.click("#tabSettings")
            page.wait_for_function("v=>document.querySelector('#wifiPower').value===v", arg=level)

    def test_aquarium_idle_and_sprite_cache(self):
        self.mock.dev.pop("pet", None)
        self.addCleanup(self.mock.dev.pop, "pet", None)
        page = self.browser.new_page()
        self.addCleanup(page.close)
        page.set_default_timeout(8000)
        page.route("https://**/*", lambda route: route.abort())
        page.add_init_script("""
          const start = window.setInterval, stop = window.clearInterval;
          window.framesDue = new Set();
          window.setInterval = function(fn,ms,...args) {
            const id = start(fn,ms,...args);
            if (ms===100) framesDue.add(id);
            return id;
          };
          window.clearInterval = function(id) { framesDue.delete(id); stop(id); };
          const draw = CanvasRenderingContext2D.prototype.drawImage;
          window.sprites = new Set();
          window.blits = 0;
          CanvasRenderingContext2D.prototype.drawImage = function(image,...args) {
            if (this.canvas.id==="reef" && image.width===54) {
              sprites.add(image); blits++;
            }
            return draw.call(this,image,...args);
          };
        """)
        page.goto(self.base + "/")
        page.wait_for_selector('.conv[data-key="c:0"]')
        self.assertEqual(page.evaluate("framesDue.size"), 0)
        with page.expect_response(lambda r: "op=pet" in r.url):
            page.click("#tabAquarium")
        with self.mock.lock:
            self.mock.dev["pet"].update(species=554, age=420)
        page.click("#petPower")
        page.wait_for_function("blits>=4")
        self.assertEqual(page.evaluate("[framesDue.size,sprites.size]"), [1, 1])
        page.emulate_media(reduced_motion="reduce")
        page.wait_for_function("framesDue.size===0")
        page.emulate_media(reduced_motion="no-preference")
        page.wait_for_function("framesDue.size===1")
        page.click("#tabChats")
        self.assertEqual(page.evaluate("framesDue.size"), 0)

    def test_animal_edition_controls(self):
        self.addCleanup(self.mock.dev.pop, "edition", None)
        self.addCleanup(self.mock.dev.pop, "pet", None)
        for edition, count in ((1,15),(2,18),(3,43),(4,1)):
            with self.subTest(edition=edition):
                with self.mock.lock:
                    self.mock.dev.pop("pet", None)
                    self.mock.dev["edition"] = edition
                page = self.browser.new_page()
                self.addCleanup(page.close)
                page.set_default_timeout(12000)
                page.route("https://**/*", lambda route: route.abort())
                page.goto(self.base+"/")
                page.wait_for_selector('.conv[data-key="c:0"]')
                page.click("#tabAquarium")
                page.click("#petPower")
                page.wait_for_selector("#reef")
                if edition==4:
                    self.assertTrue(page.is_hidden("#animalRow"))
                else:
                    self.assertEqual(page.locator("#animalSet option").count(),1)
                    self.assertEqual(page.locator("#animalKind option").count(),count+1)
                    page.select_option("#animalKind",str(767+edition))
                    with page.expect_response(lambda r: "action=species" in r.url) as response:
                        page.click('[data-care="species"]')
                    state=response.value.json()
                    self.assertEqual(state["species"]>>8,edition-1)
                    if state["species"]:
                        self.assertEqual(len(state["tile"]),128)
                page.close()

    def test_egg_adoption_and_game(self):
        self.addCleanup(self.mock.dev.pop, "pet", None)
        first = self.mock.CONTACTS[0]
        self.addCleanup(first.update, name=first["name"])
        first["name"]="Hatchery 🥚"
        for touch in (False, True):
            with self.subTest(touch=touch):
                with self.mock.lock:
                    self.mock.dev.pop("pet",None)
                page=self.browser.new_page(has_touch=touch,is_mobile=touch,
                    viewport={"width":375 if touch else 1200,"height":800})
                self.addCleanup(page.close)
                errors=[]
                page.on("pageerror",lambda e:errors.append(str(e)))
                page.set_default_timeout(10000)
                page.route("https://**/*",lambda route:route.abort())
                click=page.tap if touch else page.click
                page.goto(self.base+"/")
                page.wait_for_selector('.conv[data-key="c:0"]')
                click("#tabAquarium")
                click("#petPower")
                click("#depthView")
                page.locator("#depthView").filter(has_text="Use depth view").wait_for()
                click("#guessStart")
                page.wait_for_selector("#higher")
                for i in range(5):
                    with page.expect_response(lambda r:"action=higher" in r.url):
                        click("#higher")
                    page.locator("#gameScore").filter(has_text=f"in {i+1} rounds").wait_for()
                page.wait_for_selector("#guessStart")
                page.once("dialog",lambda dialog:dialog.dismiss())
                click('[data-care="adopt"]')
                self.assertEqual(self.mock.dev["pet"]["adoption"],0)
                page.once("dialog",lambda dialog:dialog.accept())
                click('[data-care="adopt"]')
                page.wait_for_selector('[data-care="cancelEgg"]')
                self.assertTrue(page.is_disabled("#petPower"))
                self.assertTrue(page.is_disabled('[data-care="visit"]'))
                click('[data-care="cancelEgg"]')
                page.wait_for_selector("#petPower:enabled")
                self.assertEqual(page.locator("#tank").evaluate("e=>e.scrollWidth<=e.clientWidth"),True)
                self.assertFalse(errors)
                page.close()
