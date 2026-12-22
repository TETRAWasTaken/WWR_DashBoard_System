################################################################################
#
# wwr-dashboard
#
################################################################################

WWR_DASHBOARD_VERSION = 1.0
WWR_DASHBOARD_SITE = $(BR2_EXTERNAL_WWR_DASHBOARD_PATH)/..
WWR_DASHBOARD_SITE_METHOD = local
WWR_DASHBOARD_SUPPORTS_IN_SOURCE_BUILD = NO
WWR_DASHBOARD_DEPENDENCIES = sdl2 sdl2_ttf sdl2_image host-pkgconf
WWR_DASHBOARD_CONF_OPTS = -DBUILD_TESTING=OFF

define WWR_DASHBOARD_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/fs_dashboard $(TARGET_DIR)/opt/fs-dashboard/fs_dashboard
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/pi_can_comm $(TARGET_DIR)/opt/fs-dashboard/pi_can_comm
	if [ -f $(@D)/src/frontend/assets/LOGO.png ]; then \
		$(INSTALL) -D -m 0644 $(@D)/src/frontend/assets/LOGO.png $(TARGET_DIR)/opt/fs-dashboard/LOGO.png; \
	fi
endef

$(eval $(cmake-package))
