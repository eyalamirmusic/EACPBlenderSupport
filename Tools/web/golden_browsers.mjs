// Runs GoldenPage (Tests/GoldenPage.cpp) for every golden scene, one after
// another in a single tab of any browser, for the browsers the ctest entries
// cannot drive (they run headless Chrome only). Plain node, no packages.
//
//   node golden_browsers.mjs <build>/Tests/GoldenPage.js [options] [scene...]
//
//   --browser <app>   macOS: open the page with `open -a <app>` (Firefox,
//                     Safari, "Google Chrome"); elsewhere, or with --no-open,
//                     print the URL to open by hand
//   --no-open         only print the URL
//   --out <dir>       write each frame read back there as <scene>.png
//   --timeout <s>     seconds a scene may take (default 60)
//
// The page serves GoldenPage's directory, shows each scene's GoldenPage in an
// iframe and moves on when it exits; this prints each comparison line and a
// summary, and exits with the number of scenes that failed against Metal.

import {spawn} from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';

const defaultScenes = [
    'MaterialGridStudio', 'MaterialGridDirectOnly', 'CheckerCube', 'MultiMaterial',
    'ShadowedCube', 'LitRoom', 'EmissiveStrengthTest', 'UnlitTest', 'ClearCoatTest',
    'SpecularTest', 'TransmissionTest', 'IORTestGrid', 'AttenuationTest',
];

function parseArguments(argv)
{
    const options = {app: '', browser: '', open: true, out: '', timeout: 60, scenes: []};

    for (let i = 0; i < argv.length; ++i)
    {
        const argument = argv[i];

        if (argument === '--browser')
            options.browser = argv[++i];
        else if (argument === '--no-open')
            options.open = false;
        else if (argument === '--out')
            options.out = argv[++i];
        else if (argument === '--timeout')
            options.timeout = Number(argv[++i]);
        else if (!options.app)
            options.app = path.resolve(argument);
        else
            options.scenes.push(argument);
    }

    if (!options.app || !fs.existsSync(options.app))
        throw new Error('usage: golden_browsers.mjs <build>/Tests/GoldenPage.js '
                        + '[--browser <app>] [--no-open] [--out <dir>] '
                        + '[--timeout <s>] [scene...]');

    if (options.scenes.length === 0)
        options.scenes = defaultScenes;

    return options;
}

function suitePage(scenes, timeout)
{
    const config = JSON.stringify({scenes, timeout}).replaceAll('<', '\\u003c');

    return `<!doctype html>
<html>
<head>
<meta charset="utf-8">
<title>GoldenPage in this browser</title>
<style>
  body { margin: 0; font: 13px/1.4 ui-monospace, Menlo, monospace; }
  p { margin: 8px 12px; }
  iframe { border: 0; width: 720px; height: 560px; }
</style>
</head>
<body>
<p id="status"></p>
<script>
(() =>
{
    const config = ${config};
    const status = document.getElementById('status');
    let index = 0;

    const run = () =>
    {
        if (index === config.scenes.length)
        {
            status.textContent = 'Done: this tab can be closed.';
            return;
        }

        const scene = config.scenes[index];
        status.textContent = 'Scene ' + (index + 1) + ' of ' + config.scenes.length
                             + ': ' + scene;

        const frame = document.createElement('iframe');
        const query = new URLSearchParams({relay: '1'});
        query.append('arg', scene);
        query.append('arg', '--dump');
        frame.src = 'GoldenPage.html?' + query;
        document.body.appendChild(frame);

        const started = performance.now();

        const poll = async () =>
        {
            const answer = await fetch('/finished').then(r => r.json());
            const late = performance.now() - started > config.timeout * 1000;

            if (answer.count <= index && !late)
                return setTimeout(poll, 250);

            if (late)
                await fetch('/timeout', {method: 'POST', body: scene});

            frame.remove();
            ++index;
            run();
        };

        poll();
    };

    run();
})();
</script>
</body>
</html>
`;
}

const contentTypes = {'.js': 'text/javascript; charset=utf-8',
                      '.html': 'text/html; charset=utf-8',
                      '.wasm': 'application/wasm'};

async function readBody(request)
{
    const chunks = [];

    for await (const chunk of request)
        chunks.push(chunk);

    return Buffer.concat(chunks).toString('utf8');
}

function main()
{
    let options;

    try { options = parseArguments(process.argv.slice(2)); }
    catch (error) { console.error(error.message); process.exit(2); }

    const root = path.dirname(options.app);
    const results = [];
    let current = {lines: [], exitCode: null};
    let browser = '';

    if (options.out)
        fs.mkdirSync(options.out, {recursive: true});

    const sceneName = () => options.scenes[results.length];

    const finishScene = exitCode =>
    {
        current.exitCode = exitCode;
        results.push(current);
        current = {lines: [], exitCode: null};

        if (results.length === options.scenes.length)
            setTimeout(() => summarise(), 100);
    };

    const handleEvent = event =>
    {
        if (event.kind === 'exit')
            return finishScene(Number(event.code) || 0);

        const text = String(event.text ?? '');
        const png = text.match(/^GoldenPage: png data:image\/png;base64,(.*)$/);

        if (png)
        {
            if (options.out)
                fs.writeFileSync(path.join(options.out, `${sceneName()}.png`),
                                 Buffer.from(png[1], 'base64'));
            return;
        }

        const agent = text.match(/^GoldenPage: browser (.*)$/);

        if (agent)
        {
            browser = agent[1];
            return;
        }

        current.lines.push(text);
        console.log(text);
    };

    const summarise = () =>
    {
        console.log(`\nBrowser: ${browser || 'unknown'}`);
        let failures = 0;

        options.scenes.forEach((scene, i) =>
        {
            const result = results[i];
            const metal = result.lines.find(line => line.includes('(webgpu vs metal)'));
            const verdict = result.exitCode === 0 ? 'PASS' : 'FAIL';

            if (result.exitCode !== 0)
                ++failures;

            console.log(`${verdict}  ${scene}: ${metal ?? result.lines.at(-1) ?? 'no output'}`);
        });

        console.log(`${options.scenes.length - failures} of ${options.scenes.length} `
                    + 'match the Metal goldens');
        server.close();
        process.exit(failures);
    };

    const server = http.createServer(async (request, response) =>
    {
        const url = new URL(request.url, 'http://127.0.0.1');

        if (request.method === 'POST' && url.pathname === '/events')
        {
            const body = await readBody(request);
            response.writeHead(204).end();

            try { JSON.parse(body).forEach(handleEvent); }
            catch {}

            return;
        }

        if (request.method === 'POST' && url.pathname === '/timeout')
        {
            const scene = await readBody(request);
            response.writeHead(204).end();
            current.lines.push(`GoldenPage ${scene}: timed out`);
            console.log(`GoldenPage ${scene}: timed out`);
            return finishScene(124);
        }

        if (url.pathname === '/finished')
        {
            response.writeHead(200, {'Content-Type': 'application/json'});
            return response.end(JSON.stringify({count: results.length}));
        }

        if (url.pathname === '/')
        {
            response.writeHead(200, {'Content-Type': 'text/html; charset=utf-8',
                                     'Cache-Control': 'no-store'});
            return response.end(suitePage(options.scenes, options.timeout));
        }

        const file = path.resolve(root, '.' + decodeURIComponent(url.pathname));

        if (!file.startsWith(root + path.sep) || !fs.existsSync(file))
        {
            response.writeHead(404).end();
            return;
        }

        response.writeHead(200, {'Content-Type': contentTypes[path.extname(file)]
                                                 ?? 'application/octet-stream',
                                 'Cache-Control': 'no-store'});
        fs.createReadStream(file).pipe(response);
    });

    server.listen(0, '127.0.0.1', () =>
    {
        const url = `http://127.0.0.1:${server.address().port}/`;
        console.log(`golden_browsers: serving ${url}`);

        if (options.open && options.browser && process.platform === 'darwin')
            spawn('open', ['-a', options.browser, url], {stdio: 'ignore'});
        else
            console.log(`golden_browsers: open ${url} in the browser to check`);
    });
}

main();
