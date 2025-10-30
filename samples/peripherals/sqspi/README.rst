.. _sqspi_sample:

sQSPI
#####

.. contents::
   :local:
   :depth: 2

The sQSPI sample demonstrates the use of sQSPI towards the Flash on the DK.

Requirements
************

The sample supports the following development kits:

.. tabs::

   .. group-tab:: Simple board variants

      The following board variants do **not** have DFU capabilities.

      .. list-table::
         :header-rows: 1

         * - Hardware platform
           - PCA
           - SoftDevice
           - Board target
         * - `nRF54L15 DK`_
           - PCA10156
           - S115
           - bm_nrf54l15dk/nrf54l15/cpuapp/sqspi

   .. group-tab:: MCUboot board variants

      The following board variants have DFU capabilities.

      .. list-table::
         :header-rows: 1

         * - Hardware platform
           - PCA
           - SoftDevice
           - Board target
         * - `nRF54L15 DK`_
           - PCA10156
           - S115
           - bm_nrf54l15dk/nrf54l15/cpuapp/sqspi/mcuboot

Overview
********

The sQSPI SoftPeripheral is set up and does an erase of a sector, then writes some bytes to the Flash followed by a read to confirm that the content is written.

Building and running
********************

This sample can be found under :file:`samples/peripherals/sqspi/` in the |BMshort| folder structure.

.. include:: /includes/create_sample.txt

.. include:: /includes/configure_and_build_sample.txt

.. include:: /includes/program_sample.txt

Testing
=======

You can test this sample by performing the following steps:

1. Compile and program the application.
#. Observe that the ``Flash data_w[x] == data_r[x]`` message is logged.
#. Observe that the ``sQSPI deactivated`` message is logged.
