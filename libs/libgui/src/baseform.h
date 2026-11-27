/*
# PostgreSQL Database Modeler (pgModeler)
#
# (c) Copyright 2006-2026 - Raphael Araújo e Silva <raphael@pgmodeler.io>
#
# DEVELOPMENT, MAINTENANCE AND COMMERCIAL DISTRIBUTION BY:
# Nullptr Labs Software e Tecnologia LTDA <contact@nullptrlabs.io>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation version 3.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# The complete text of GPLv3 is at LICENSE file on source code root directory.
# Also, you can get the complete GNU General Public License at <http://www.gnu.org/licenses/>
*/

/**
\ingroup libgui
\class BaseForm
\brief A basic form implementation, contains only an apply and a cancel button.
*/

#ifndef BASE_FORM_H
#define BASE_FORM_H

#include "ui_baseform.h"
#include "messagebox.h"
#include "dbobjects/baseobjectwidget.h"
#include <type_traits>

class __libgui BaseForm: public QDialog, public Ui::BaseForm {
	Q_OBJECT

	private:
		bool track_changes,

		has_changes,

		prevent_close;

		//! \brief Store the reference to the main widget
		QWidget *main_wgt;

		//! \brief Store the reference to the installed tab order manager in main widget
		QObject *tab_order_mng;

		/*! \brief Resizes the dialog according to the minimum sizes of the provided widget.
				If the widget size exceed 70% of the screen size a scroll area will be created and
				the widget reparented to it. If the minimum size of the widget is 0 then the size
				is automatically calculated (no so precise). This method acts only in height and
				try to preserve the minimum width */
		void resizeForm(QWidget *widget);

		void closeEvent(QCloseEvent *event) override;

	public:
		BaseForm(QWidget * parent = nullptr, Qt::WindowFlags f = Qt::Widget);

		void setButtonConfiguration(Messagebox::ButtonsId button_conf = Messagebox::OkCancelButtons);

		/*! \brief Prevents the form closing by rejecting the QCloseEvent instance
		 *  in closeEvent().This method is useful for control whether the form
		 *  can be closed during specific operations */
		void setPreventClose(bool value);

		/*! \brief Toggles the fields' change statuses. If a single field is changed
		 *  and the user hits ESC or tries to close the form, a confirmation message
		 *  will appear. This avoids data loss by accidental closing.
		 *  A list of excluded widget names can be provided. If those widget names
		 *  are found they will not have changes tracked */
		void enableTrackChanges(bool enable, QStringList excl_wgts = {});

		//! \brief Sets the current form size as the minimum size
		void adjustMinimumSize();

		/*! \brief Install an instace of TabOrderManager in the form so
		 *  tab order can be properly handled no matter the positions of the
		 *	fields in the main widget */
		void installTabManager();

		/*! \brief Injects the specified object into the form and turns it the main widget.
		 * The widget is reparented to the stack widget within the form. */
		void setMainWidget(QWidget *widget);

		/*! \brief Injects the specified object into the form and turns it the main widget.
		 * The widget is reparented to the stack widget within the form.
		 * The accept_slot is the fucntion pointer to the slot from the provided widget that can be
		 * optionally used to replace the default accept() of the form's footer aplly button.
		 * The accept_on_return when true causes BaseForm to auto-accept when accept_slot
		 * successfully returns (not throws exception) */
		template <class Class, typename Slot>
		void setMainWidget(Class *widget, Slot accept_slot, bool accept_on_return = false);

		/*! \brief Injects the specified object into the form and turns it the main widget.
		 * The widget is reparented to the stack widget within the form.
		 * The accept_slot is the fucntion pointer to the slot from the provided widget that can be
		 * optionally used to replace the default accept() of the form's footer aplly button.
		 * The cancel_slot is the fucntion pointer to the slot from the provided widget that can be
		 * optionally used to replace the default reject() of the form's footer cancel button.*/
		template <class Class, typename Slot>
		void setMainWidget(Class *widget, Slot accept_slot, Slot cancel_slot);

		/*! \brief Injects the specified object into the form and turns it the main widget.
		 *  The widget is reparented to the stack widget within the form. This version of method
		 *  does additional configurations like signal connection, automatic sizing and
		 *  custom title configuration based upont the object handled by the BaseObjectWidget instance. */
		template <class Class, std::enable_if_t<std::is_base_of_v<BaseObjectWidget, Class>, bool> = true>
		void setMainWidget(Class *widget)
		{
			if(!widget)
				return;

			if(widget->getHandledObjectType()!=ObjectType::BaseObject && widget->windowTitle().isEmpty())
				setWindowTitle(tr("%1 properties").arg(BaseObject::getTypeName(widget->getHandledObjectType())));
			else
				setWindowTitle(widget->windowTitle());

			accept_btn->setDisabled(widget->isHandledObjectProtected());
			resizeForm(widget);
			setButtonConfiguration(Messagebox::OkCancelButtons);

			connect(reject_btn, &QPushButton::clicked, this, &BaseForm::reject);

			/* The configuration is cancelled only when the form is really closed without being applied: by the
			 * cancel button, the Esc key or the window itself, but not if the user chooses to keep editing it */
			connect(this, &BaseForm::rejected, widget, __slot(widget, Class::cancelConfiguration));

			connect(accept_btn, &QPushButton::clicked, widget, __slot(widget, Class::applyConfiguration));
			connect(widget, &BaseObjectWidget::s_closeRequested, this, &BaseForm::accept);
		}

	private slots:
		void setFieldChanged();

	public slots:
		void reject() override;
};

template <class Class, typename Slot>
void BaseForm::setMainWidget(Class *widget, Slot accept_slot, bool accept_on_return)
{
	if(!widget)
		return;

	setMainWidget(widget);
	disconnect(accept_btn, nullptr, this, nullptr);

	if(accept_on_return)
	{
		connect(accept_btn, &QPushButton::clicked, this, [this, widget, accept_slot](){
			__trycatch (
				std::invoke(accept_slot, widget);
				accept();
			)
		});
	}
	else
		connect(accept_btn, &QPushButton::clicked, widget, accept_slot);
}

template <class Class, typename Slot>
void BaseForm::setMainWidget(Class *widget, Slot accept_slot, Slot cancel_slot)
{
	if(!widget)
		return;

	setMainWidget(widget, accept_slot);
	connect(this, &BaseForm::rejected, widget, cancel_slot);
}

#endif
