FROM php:8.1-apache

RUN apt-get update && apt-get install -y --no-install-recommends \
      libpng-dev libjpeg-dev libfreetype6-dev libzip-dev libxml2-dev \
      mariadb-client unzip git curl imagemagick \
  && docker-php-ext-configure gd --with-jpeg --with-freetype \
  && docker-php-ext-install -j"$(nproc)" gd pdo_mysql mysqli zip opcache exif \
  && a2enmod rewrite headers \
  && rm -rf /var/lib/apt/lists/*

# Drush 8 is the last Drush that supports Drupal 7
RUN curl -fsSL -o /usr/local/bin/drush https://github.com/drush-ops/drush/releases/download/8.4.12/drush.phar \
  && chmod +x /usr/local/bin/drush

RUN { \
    echo 'memory_limit=512M'; \
    echo 'upload_max_filesize=2G'; \
    echo 'post_max_size=2G'; \
    echo 'max_execution_time=600'; \
    echo 'max_input_vars=5000'; \
    echo 'error_reporting=E_ALL & ~E_DEPRECATED & ~E_STRICT'; \
    echo 'display_errors=Off'; \
    echo 'log_errors=On'; \
  } > /usr/local/etc/php/conf.d/mukurtu.ini \
  && sed -ri 's!AllowOverride None!AllowOverride All!g' /etc/apache2/apache2.conf

RUN mkdir -p /var/private && chown www-data:www-data /var/private
WORKDIR /var/www/html

# The local MariaDB has no TLS; newer mariadb-client requires it by default.
RUN printf '[client]\nskip-ssl\n' > /etc/mysql/conf.d/zz-no-ssl.cnf
