// GoldenPage's half in the page (a --pre-js): reads the frame a WebGPU canvas
// presents back, which can only be done in the task that drew it, before the
// page presents the frame and expires the canvas's texture.
Module.goldenPage = (() =>
{
    let capture = null;

    // The app's page shows an uncaught error without relaying it, and a
    // browser without a console to read (one opened by golden_browsers.mjs)
    // would then just time out.
    if (typeof addEventListener === 'function')
    {
        addEventListener('error', event => err(`GoldenPage: page error: ${event.message}`));
        addEventListener('unhandledrejection',
                         event => err(`GoldenPage: unhandled rejection: ${event.reason}`));
    }

    const copyCanvas = (canvas, dump) =>
    {
        const copy = document.createElement('canvas');
        copy.width = canvas.width;
        copy.height = canvas.height;
        const context = copy.getContext('2d');
        context.drawImage(canvas, 0, 0);
        capture = context.getImageData(0, 0, copy.width, copy.height).data;

        if (dump)
            out(`GoldenPage: png ${copy.toDataURL('image/png')}`);
    };

    return {
        // Counts the frames presented on a canvas of this size and copies the
        // one numbered `frames` in a microtask of the frame that drew it.
        watch(width, height, frames, dump)
        {
            if (!globalThis.GPUCanvasContext)
                return;

            const getCurrentTexture = GPUCanvasContext.prototype.getCurrentTexture;
            let seen = 0;

            GPUCanvasContext.prototype.getCurrentTexture = function(...args)
            {
                const texture = getCurrentTexture.apply(this, args);
                const canvas = this.canvas;

                if (canvas.width === width && canvas.height === height
                    && ++seen === frames)
                    queueMicrotask(() => copyCanvas(canvas, dump));

                return texture;
            };
        },

        hasCapture()
        {
            return capture !== null;
        },

        take(destination)
        {
            HEAPU8.set(capture, destination);
        },

        pixelRatio()
        {
            return typeof devicePixelRatio === 'number' && devicePixelRatio > 0
                       ? devicePixelRatio
                       : 1;
        },

        printBrowser()
        {
            if (typeof navigator !== 'undefined')
                out(`GoldenPage: browser ${navigator.userAgent}`);
        },
    };
})();
