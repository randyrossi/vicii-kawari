all: subdirs

subdirs:
	$(MAKE) -C lumatest
	$(MAKE) -C rgbtest
	$(MAKE) -C mathtest
	$(MAKE) -C regtest
	$(MAKE) -C newdev
	$(MAKE) -C copyfill
	$(MAKE) -C dma
	$(MAKE) -C blitter
	$(MAKE) -C hires
	$(MAKE) -C sprcoll
	$(MAKE) -C caps
	$(MAKE) -C enhspr
	$(MAKE) -C reactivate

clean:
	$(MAKE) -C lumatest clean
	$(MAKE) -C rgbtest clean
	$(MAKE) -C mathtest clean
	$(MAKE) -C regtest clean
	$(MAKE) -C newdev clean
	$(MAKE) -C copyfill clean
	$(MAKE) -C dma clean
	$(MAKE) -C blitter clean
	$(MAKE) -C hires clean
	$(MAKE) -C sprcoll clean
	$(MAKE) -C caps clean
	$(MAKE) -C enhspr clean
	$(MAKE) -C reactivate clean
